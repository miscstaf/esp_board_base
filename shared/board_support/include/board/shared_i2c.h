#pragma once
namespace shared_i2c {
bool begin();
// Cover the complete Wire transaction INCLUDING reading its shared RX buffer.
class Lock {
    bool acquired_;
public:
    Lock();
    ~Lock();
    explicit operator bool() const { return acquired_; }
    Lock(const Lock &) = delete;
    Lock &operator=(const Lock &) = delete;
};
}
