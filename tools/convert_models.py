# /// script
# requires-python = ">=3.11,<3.14"
# dependencies = ["onnx", "onnxslim", "onnxconverter-common", "numpy"]
# ///
"""Builds the model files the app downloads.

Every output file follows one contract, so the engine has no code for any single model:
  - images are float32 NCHW RGB from 0 to 1, at a fixed size
  - masks are float32 N1HW from 0 to 1
  - the "transparent.*" metadata says what the model does
Weights are stored as int8 with one scale per channel and expand at load time.
"""

import argparse
import hashlib
import json
import urllib.request
import warnings
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np
import onnx
import onnxslim
from onnx import TensorProto, helper, numpy_helper, version_converter
from onnxconverter_common import float16

HF = "https://huggingface.co"
PHIPS = "https://github.com/Phhofm/models/releases/download"
IMAGENET = ((0.485, 0.456, 0.406), (0.229, 0.224, 0.225))


@dataclass
class Recipe:
    task: str
    name: str
    license: str
    source: str
    size: int
    data: str = ""  # external weights, named as the source file expects them
    scale: int = 1
    normalize: tuple | None = None
    sigmoid: bool = False
    output_scale: float = 1.0
    int8: bool = True
    half: bool = True  # compute in float16
    smallest_int8: int = 4096  # weights with fewer values keep their precision
    extra: dict = field(default_factory=dict)


RECIPES = {
    "ben2": Recipe(
        "segment", "BEN2", "MIT",
        f"{HF}/onnx-community/BEN2-ONNX/resolve/main/onnx/model_fp16.onnx",
        1024, normalize=IMAGENET),
    "birefnet-lite": Recipe(
        "segment", "BiRefNet lite", "MIT",
        f"{HF}/wonfy/BiRefNet_lite-ONNX-webgpu/resolve/main/onnx/model_fp16.onnx",
        1024, normalize=IMAGENET, sigmoid=True),
    "vitmatte-small": Recipe(
        "matte", "ViTMatte", "Apache-2.0",
        f"{HF}/Xenova/vitmatte-small-composition-1k/resolve/main/onnx/model.onnx",
        512, normalize=((0.5,) * 3, (0.5,) * 3)),
    "esrgan-2x": Recipe(
        "upscale", "ESRGAN", "CC-BY-4.0, Philip Hofmann",
        f"{PHIPS}/2xNomosUni_esrgan_multijpg/2xNomosUni_esrgan_multijpg_fp32_opset17.onnx",
        256, scale=2),
    "compact-2x": Recipe(
        "upscale", "Compact", "CC-BY-4.0, Philip Hofmann",
        f"{PHIPS}/2xNomosUni_compact_multijpg/2xNomosUni_compact_multijpg_fp32_opset17.onnx",
        256, scale=2),
    "scunet-denoise": Recipe(
        "restore", "SCUNet", "Apache-2.0",
        f"{HF}/Heliosoph/scunet-onnx/resolve/main/scunet_color_real_psnr.onnx",
        256, data="scunet_color_real_psnr.onnx.data"),
    "lama-inpaint": Recipe(
        "inpaint", "LaMa", "Apache-2.0",
        f"{HF}/Carve/LaMa-ONNX/resolve/main/lama_fp32.onnx",
        512, output_scale=1 / 255,
        half=False,  # its Fourier transforms need the range of float32
        smallest_int8=20_000),  # rounding its first layer tints the result
    "depth-anything-v2-small": Recipe(
        "depth", "Depth Anything V2 Small", "Apache-2.0",
        f"{HF}/onnx-community/depth-anything-v2-small/resolve/main/onnx/model_fp16.onnx",
        518, normalize=IMAGENET),
}


def download(url: str, target: Path) -> Path:
    if not target.exists():
        partial = target.with_suffix(".part")
        urllib.request.urlretrieve(url, partial)
        partial.rename(target)
    return target


def fetch(key: str, recipe: Recipe, cache: Path) -> onnx.ModelProto:
    folder = cache / key
    folder.mkdir(parents=True, exist_ok=True)
    if recipe.data:
        download(f"{recipe.source.rsplit('/', 1)[0]}/{recipe.data}", folder / recipe.data)
    return onnx.load(download(recipe.source, folder / "source.onnx"))


def split_trimap(model: onnx.ModelProto) -> None:
    """Matting models take the image and the trimap as one input with four channels."""
    graph = model.graph
    joined = graph.input[0].name
    del graph.input[:]
    for name, channels in (("image", 3), ("trimap", 1)):
        graph.input.append(helper.make_tensor_value_info(
            name, TensorProto.FLOAT, [None, channels, None, None]))
    graph.node.insert(0, helper.make_node("Concat", ["image", "trimap"], [joined], axis=1))


def fix_shapes(model: onnx.ModelProto, size: int) -> None:
    """Exports often reuse the input's axis names for a larger output, which breaks buffer reuse."""
    del model.graph.value_info[:]
    for value in model.graph.input:
        dims = value.type.tensor_type.shape.dim
        channels = dims[1].dim_value
        for dim, length in zip(dims, (1, channels, size, size)):
            dim.Clear()
            dim.dim_value = length
    for value in model.graph.output:
        value.type.tensor_type.ClearField("shape")


def constant(graph: onnx.GraphProto, name: str, value) -> str:
    graph.initializer.append(numpy_helper.from_array(np.asarray(value), name))
    return name


def wrap(model: onnx.ModelProto, recipe: Recipe) -> None:
    """Moves normalisation and output scaling into the graph."""
    graph = model.graph
    source = graph.input[0].name
    if recipe.normalize:
        mean, std = (np.array(v, np.float32).reshape(1, 3, 1, 1) for v in recipe.normalize)
        for node in graph.node:
            node.input[:] = ["normalized" if i == source else i for i in node.input]
        graph.node.insert(0, helper.make_node(
            "Sub", [source, constant(graph, "mean", mean)], ["centred"]))
        graph.node.insert(1, helper.make_node(
            "Div", ["centred", constant(graph, "std", std)], ["normalized"]))

    output = graph.output[0].name
    if recipe.sigmoid:
        graph.node.append(helper.make_node("Sigmoid", [output], ["activated"]))
        output = "activated"
    if recipe.output_scale != 1.0:
        factor = constant(graph, "output_scale", np.float32(recipe.output_scale))
        graph.node.append(helper.make_node("Mul", [output, factor], ["scaled"]))
        output = "scaled"
    graph.output[0].name = output


def replace_scatter(model: onnx.ModelProto) -> None:
    """RealPLKSR writes back its first channels with ScatterND, Concat does it far faster."""
    graph = model.graph
    producers = {name: node for node in graph.node for name in node.output}
    weights = {tensor.name: tensor for tensor in graph.initializer}
    nodes = []
    for index, node in enumerate(graph.node):
        update = producers.get(node.input[2]) if node.op_type == "ScatterND" else None
        if update is None or update.op_type != "Conv":
            nodes.append(node)
            continue
        channels = weights[update.input[1]].dims[0]
        names = [constant(graph, f"scatter{index}_{key}", np.array([value])) for key, value in
                 (("start", channels), ("end", 2**31 - 1), ("axis", 1))]
        rest = f"scatter{index}_rest"
        nodes.append(helper.make_node("Slice", [node.input[0], *names], [rest]))
        nodes.append(helper.make_node("Concat", [node.input[2], rest], [node.output[0]], axis=1))
    del graph.node[:]
    graph.node.extend(nodes)


def is_mask(values: np.ndarray) -> bool:
    """Attention masks hold only zero and one other value, so int8 stores them exactly."""
    if values.dtype not in (np.float16, np.float32) or values.size < 4096:
        return False
    found = np.unique(values)
    return len(found) == 2 and 0 in found


def quantize_weights(model: onnx.ModelProto, smallest: int) -> None:
    graph = model.graph
    users: dict[str, list] = {}
    for node in graph.node:
        for name in node.input:
            users.setdefault(name, []).append(node)

    def channel_axis(node: onnx.NodeProto, rank: int) -> int | None:
        if node.op_type == "Conv":
            return 0
        if node.op_type == "ConvTranspose":
            return 1
        if node.op_type == "MatMul":
            return rank - 1
        if node.op_type == "Gemm":
            return 0 if any(a.name == "transB" and a.i for a in node.attribute) else 1
        return None

    kept, expand = [], []

    def add_quantized(name: str, values: np.ndarray, scale: np.ndarray, axis: int | None) -> None:
        shape = [1] * values.ndim
        if axis is not None:
            shape[axis] = -1
        levels = np.round(values.astype(np.float32) / scale.reshape(shape))
        kept.extend([
            numpy_helper.from_array(np.clip(levels, -127, 127).astype(np.int8), f"{name}_int8"),
            numpy_helper.from_array(scale, f"{name}_scale"),
            numpy_helper.from_array(np.zeros_like(scale, np.int8), f"{name}_zero")])
        half = values.dtype == np.float16
        attributes = {} if axis is None else {"axis": axis}
        expand.append(helper.make_node(
            "DequantizeLinear", [f"{name}_int8", f"{name}_scale", f"{name}_zero"],
            [f"{name}_wide" if half else name], **attributes))
        if half:
            expand.append(helper.make_node("Cast", [f"{name}_wide"], [name],
                                           to=TensorProto.FLOAT16))

    for tensor in graph.initializer:
        values = numpy_helper.to_array(tensor)
        nodes = users.get(tensor.name, [])
        if is_mask(values):
            peak = np.abs(values.astype(np.float32)).max()
            add_quantized(tensor.name, values, np.asarray(peak / 127, np.float32), None)
            continue
        axes = {channel_axis(node, values.ndim) for node in nodes}
        if values.dtype not in (np.float16, np.float32) or values.size < smallest or \
                values.ndim < 2 or len(axes) != 1 or None in axes:
            kept.append(tensor)
            continue
        axis = axes.pop()
        others = tuple(i for i in range(values.ndim) if i != axis)
        peak = np.abs(values.astype(np.float32)).max(axis=others)
        add_quantized(tensor.name, values, np.maximum(peak, 1e-8) / 127, axis)
    nodes = [*expand, *graph.node]
    del graph.node[:], graph.initializer[:]
    graph.node.extend(nodes)
    graph.initializer.extend(kept)


def convert(key: str, recipe: Recipe, cache: Path) -> onnx.ModelProto:
    model = fetch(key, recipe, cache)
    if model.opset_import[0].version < 13:  # the first with int8 weights per channel
        model = version_converter.convert_version(model, 17)
    if recipe.task == "matte":
        split_trimap(model)
    fix_shapes(model, recipe.size)
    wrap(model, recipe)
    model = onnxslim.slim(model)
    replace_scatter(model)
    if recipe.half and not any(
            node.op_type == "Cast" and node.attribute[0].i == TensorProto.FLOAT16
            for node in model.graph.node):
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")  # tiny weights round to the smallest float16
            model = float16.convert_float_to_float16(model, keep_io_types=True)
    model = onnxslim.slim(model)
    if recipe.int8:
        quantize_weights(model, recipe.smallest_int8)
    for node in model.graph.node:
        node.name = node.doc_string = ""
    del model.graph.value_info[:]
    del model.metadata_props[:]
    helper.set_model_props(model, {
        "transparent.format": "1",
        "transparent.task": recipe.task,
        "transparent.name": recipe.name,
        "transparent.license": recipe.license,
        "transparent.source": recipe.source,
        "transparent.scale": str(recipe.scale),
        "transparent.size": str(recipe.size),
        **recipe.extra,
    })
    return model


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("keys", nargs="*", choices=[[], *RECIPES], help="default: all")
    parser.add_argument("-o", "--output", type=Path, default=Path("models"))
    parser.add_argument("--cache", type=Path, default=Path("models/sources"))
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    for key in args.keys or RECIPES:
        path = args.output / f"{key}.onnx"
        onnx.save(convert(key, RECIPES[key], args.cache), path)
        digest = hashlib.sha256(path.read_bytes()).hexdigest()
        print(json.dumps({"file": path.name, "size": path.stat().st_size, "sha256": digest}),
              flush=True)


if __name__ == "__main__":
    main()
