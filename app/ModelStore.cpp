#include "ModelStore.h"

#include "transparent/Error.h"

#include <QFileInfo>
#include <QNetworkReply>
#include <QStandardPaths>

#include <algorithm>

using transparent::Model;
using transparent::Task;

namespace {

constexpr auto kSource =
    "https://forge.db-serve.com/dbajan/transparent-models/media/branch/main/onnx/";

QString taskName(Task task) {
    switch (task) {
        case Task::Segment: return QStringLiteral("segment");
        case Task::Matte: return QStringLiteral("matte");
        case Task::Restore: return QStringLiteral("restore");
        case Task::Upscale: return QStringLiteral("upscale");
        case Task::Inpaint: return QStringLiteral("inpaint");
        case Task::Depth: return QStringLiteral("depth");
    }
    return {};
}

QDir defaultFolder() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
                QStringLiteral("/models"));
}

QUrl defaultSource() {
    return QUrl(qEnvironmentVariable("TRANSPARENT_MODEL_SOURCE", QLatin1String(kSource)));
}

} // namespace

ModelStore::ModelStore(QObject* parent) : ModelStore(defaultFolder(), defaultSource(), parent) {}

ModelStore::ModelStore(const QDir& folder, const QUrl& source, QObject* parent)
    : QAbstractListModel(parent), folder_(folder), source_(source) {
    // The first entry of a task is its default. Written by tools/convert_models.py.
    const auto add = [this](const char* key, const char* task, const char* name,
                            const QString& summary, const char* license, qint64 bytes,
                            const char* sha256) {
        Entry entry;
        entry.key = QLatin1String(key);
        entry.name = QLatin1String(name);
        entry.summary = summary;
        entry.license = QLatin1String(license);
        entry.task = QLatin1String(task);
        entry.bytes = bytes;
        entry.sha256 = QByteArray::fromHex(sha256);
        entries_.push_back(std::move(entry));
    };
    add("ben2", "segment", "BEN2", tr("Most reliable at telling what the subject is"), "MIT",
        115'235'023,
        "7143f4fbe41312a04d6aab6fc9fafd97cf8a53606d8129cda063b435985d6432");
    add("birefnet-lite", "segment", "BiRefNet lite", tr("Smaller alternative for simple subjects"),
        "MIT", 72'968'529,
        "545edd733636871e7fa15f67317c5e3c4595c21425b0c73c2eefa9c88cc3410e");
    add("vitmatte-small", "matte", "ViTMatte", tr("Traces the subject's edge, down to hair"),
        "Apache-2.0", 28'437'487,
        "bbf1dee06927f42cec92769396d41fe525ca0dbc51a709e0f0aff830aef7ca53");
    add("esrgan-2x", "upscale", "ESRGAN", tr("Crisp, natural detail"),
        "CC-BY-4.0, Philip Hofmann", 17'062'429,
        "9a1f0aa6ae3486f0ec9d9b66058c143fdc13a710554c8d77c1083229e80e8f96");
    add("compact-2x", "upscale", "Compact", tr("Five times faster, a little softer"),
        "CC-BY-4.0, Philip Hofmann", 622'689,
        "fbb93787c2aa516feafd37a12459779d2e5a6ef459d0eebb3106d173324d31ba");
    add("scunet-denoise", "restore", "SCUNet", tr("Removes noise, grain and JPEG artifacts"), "Apache-2.0",
        24'723'586,
        "1336f0d1e4818f998b26a42d32e9acf69a589b9a25b45c2d09251fa1b3e3dc77");
    add("lama-inpaint", "inpaint", "LaMa", tr("Fills in what was behind erased objects"),
        "Apache-2.0", 56'897'951,
        "72bc1e98c67e42cd06917ba2765399ce00b47faf0eaa0ffcdc978f6d17b26060");
    add("depth-anything-v2-small", "depth", "Depth Anything V2",
        tr("Makes background blur follow distance"), "Apache-2.0", 25'655'913,
        "cdf570c8560fca0dcf2260f275bea99e853e902be8c60023f7704c9ec80d2cbf");
    scan();
}

void ModelStore::scan() {
    beginResetModel();
    std::erase_if(entries_, [](const Entry& entry) { return entry.custom; });
    for (Entry& entry : entries_) {
        // A file of another size is an outdated or damaged copy
        entry.installed = QFileInfo(fileFor(entry)).size() == entry.bytes;
    }
    for (const QFileInfo& file : folder_.entryInfoList({QStringLiteral("*.onnx")}, QDir::Files)) {
        const QString key = file.completeBaseName();
        if (indexOf(key) >= 0) {
            continue;
        }
        try {
            const auto info = Model::inspect(file.filesystemAbsoluteFilePath());
            Entry entry;
            entry.key = key;
            entry.name = QString::fromStdString(info.name);
            entry.summary = tr("Added by you");
            entry.license = QString::fromStdString(info.license);
            entry.task = taskName(info.task);
            entry.bytes = file.size();
            entry.custom = entry.installed = true;
            entries_.push_back(std::move(entry));
        } catch (const transparent::Error& error) {
            qWarning("Skipping %s: %s", qPrintable(file.fileName()), error.what());
        }
    }
    // The order the settings show, a stable sort keeps the default of each task first
    std::ranges::stable_sort(entries_, {}, [](const Entry& entry) {
        static const QStringList order{"inpaint", "restore", "segment",
                                       "matte",   "depth",   "upscale"};
        return order.indexOf(entry.task);
    });
    endResetModel();
    announce();
}

int ModelStore::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(entries_.size());
}

QVariant ModelStore::data(const QModelIndex& index, int role) const {
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Entry& entry = entries_[static_cast<std::size_t>(index.row())];
    switch (role) {
        case KeyRole: return entry.key;
        case NameRole: return entry.name;
        case SummaryRole: return entry.summary;
        case LicenseRole: return entry.license;
        case TaskRole: return entry.task;
        case BytesRole: return entry.bytes;
        case InstalledRole: return entry.installed;
        case ProgressRole: return progress(entry.key);
        case ErrorRole: return entry.error;
        case CustomRole: return entry.custom;
        default: return {};
    }
}

QHash<int, QByteArray> ModelStore::roleNames() const {
    return {{KeyRole, "key"},           {NameRole, "name"},         {SummaryRole, "summary"},
            {LicenseRole, "license"},   {TaskRole, "task"},         {BytesRole, "bytes"},
            {InstalledRole, "installed"}, {ProgressRole, "progress"}, {ErrorRole, "error"},
            {CustomRole, "custom"}};
}

int ModelStore::indexOf(const QString& key) const {
    const auto found = std::find_if(entries_.begin(), entries_.end(),
                                    [&](const Entry& entry) { return entry.key == key; });
    return found == entries_.end() ? -1 : static_cast<int>(found - entries_.begin());
}

QString ModelStore::fileFor(const Entry& entry) const {
    return folder_.filePath(entry.key + QStringLiteral(".onnx"));
}

QString ModelStore::path(const QString& key) const {
    const int row = indexOf(key);
    return row >= 0 && entries_[row].installed ? fileFor(entries_[row]) : QString();
}

qint64 ModelStore::installedBytes() const {
    qint64 total = 0;
    for (const Entry& entry : entries_) {
        total += entry.installed ? entry.bytes : 0;
    }
    return total;
}

qint64 ModelStore::bytes(const QString& key) const {
    const int row = indexOf(key);
    return row < 0 ? 0 : entries_[row].bytes;
}

qreal ModelStore::progress(const QString& key) const {
    const int row = indexOf(key);
    if (row < 0 || !entries_[row].reply) {
        return -1.0;
    }
    return static_cast<qreal>(entries_[row].received) / static_cast<qreal>(entries_[row].bytes);
}

QString ModelStore::error(const QString& key) const {
    const int row = indexOf(key);
    return row < 0 ? QString() : entries_[row].error;
}

QString ModelStore::name(const QString& key) const {
    const int row = indexOf(key);
    return row < 0 ? QString() : entries_[row].name;
}

QStringList ModelStore::keysFor(const QString& task) const {
    QStringList keys;
    for (const Entry& entry : entries_) {
        if (entry.task == task) {
            keys << entry.key;
        }
    }
    return keys;
}

void ModelStore::announce() {
    ++revision_;
    emit changed();
}

void ModelStore::update(int row) {
    emit dataChanged(index(row), index(row));
    announce();
}

void ModelStore::install(const QString& key) {
    const int row = indexOf(key);
    if (row < 0 || entries_[row].installed || entries_[row].reply) {
        return;
    }
    Entry& entry = entries_[row];
    entry.error.clear();
    entry.received = 0;
    folder_.mkpath(QStringLiteral("."));
    auto file = std::make_shared<QSaveFile>(fileFor(entry));
    if (!file->open(QIODevice::WriteOnly)) {
        entry.error = file->errorString();
        update(row);
        emit finished(key, entry.error);
        return;
    }
    auto hash = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
    QNetworkRequest request(source_.resolved(QUrl(key + QStringLiteral(".onnx"))));
    request.setTransferTimeout(std::chrono::seconds(30));
    QNetworkReply* reply = network_.get(request);
    entry.reply = reply;

    const auto receive = [this, key, reply, file, hash] {
        const QByteArray data = reply->readAll();
        hash->addData(data);
        file->write(data);
        const int current = indexOf(key);
        entries_[current].received += data.size();
        update(current);
    };
    connect(reply, &QNetworkReply::readyRead, this, receive);
    connect(reply, &QNetworkReply::finished, this, [this, key, reply, file, hash, receive] {
        receive();
        reply->deleteLater();
        const int current = indexOf(key);
        Entry& target = entries_[current];
        target.reply = nullptr;
        if (reply->error() == QNetworkReply::OperationCanceledError) {
            update(current);
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            target.error = tr("Download failed: %1").arg(reply->errorString());
        } else if (hash->result() != target.sha256) {
            target.error = tr("The download was damaged, please try again");
        } else if (!file->commit()) {
            target.error = file->errorString();
        } else {
            target.installed = true;
        }
        update(current);
        emit finished(key, target.error);
    });
    update(row);
}

void ModelStore::cancel(const QString& key) {
    const int row = indexOf(key);
    if (row >= 0 && entries_[row].reply) {
        entries_[row].reply->abort();
    }
}

void ModelStore::remove(const QString& key) {
    const int row = indexOf(key);
    if (row < 0 || !entries_[row].installed) {
        return;
    }
    QFile file(fileFor(entries_[row]));
    if (!file.remove()) {
        entries_[row].error = file.errorString();
        update(row);
        return;
    }
    if (entries_[row].custom) {
        scan();
        return;
    }
    entries_[row].installed = false;
    update(row);
}

QString ModelStore::import(const QUrl& file) {
    const QFileInfo source(file.toLocalFile());
    try {
        Model::inspect(source.filesystemAbsoluteFilePath());
    } catch (const transparent::Error& error) {
        return QString::fromUtf8(error.what());
    }
    const QString key = source.completeBaseName();
    if (indexOf(key) >= 0) {
        return tr("There is already a model called %1").arg(key);
    }
    folder_.mkpath(QStringLiteral("."));
    QFile original(source.absoluteFilePath());
    if (!original.copy(folder_.filePath(key + QStringLiteral(".onnx")))) {
        return original.errorString();
    }
    scan();
    return {};
}
