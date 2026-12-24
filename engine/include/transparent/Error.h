#pragma once

#include <stdexcept>

namespace transparent {

class Error : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Missing, corrupt, or unsupported model file
class ModelError : public Error {
public:
    using Error::Error;
};

// The GPU or its driver failed, the CPU may still work
class DeviceError : public Error {
public:
    using Error::Error;
};

class OutOfMemory : public Error {
public:
    using Error::Error;
};

// The progress callback asked to stop
class Cancelled : public Error {
public:
    Cancelled() : Error("cancelled") {}
};

} // namespace transparent
