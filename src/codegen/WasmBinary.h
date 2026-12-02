#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace imp::wasm {

constexpr std::uint8_t I32 = 0x7f;
constexpr std::uint8_t I64 = 0x7e;
constexpr std::uint8_t F64 = 0x7c;
constexpr std::uint8_t Void = 0x40;

// The binary format uses unsigned LEB128 for indices and signed LEB128
// for integer constants. All section/body lengths count encoded bytes.
struct Bytes : std::vector<std::uint8_t> {
    void byte(std::uint8_t value) {
        push_back(value);
    }
    void u32(std::uint32_t value) {
        do {
            auto next = static_cast<std::uint8_t>(value & 0x7f);
            value >>= 7;
            byte(next | (value ? 0x80 : 0));
        } while (value);
    }
    void signedLeb(std::int64_t value) {
        bool more = true;
        while (more) {
            auto next = static_cast<std::uint8_t>(value & 0x7f);
            value >>= 7;
            more = !((value == 0 && !(next & 0x40)) || (value == -1 && (next & 0x40)));
            byte(next | (more ? 0x80 : 0));
        }
    }
    void append(const Bytes &bytes) {
        insert(end(), bytes.begin(), bytes.end());
    }
    void name(const std::string &value) {
        u32(static_cast<std::uint32_t>(value.size()));
        insert(end(), value.begin(), value.end());
    }
    void section(std::uint8_t id, const Bytes &contents) {
        byte(id);
        u32(static_cast<std::uint32_t>(contents.size()));
        append(contents);
    }
    void indexed(std::uint8_t opcode, std::uint32_t index) {
        byte(opcode);
        u32(index);
    }
    void get(std::uint32_t index) {
        indexed(0x20, index);
    }
    void set(std::uint32_t index) {
        indexed(0x21, index);
    }
    void tee(std::uint32_t index) {
        indexed(0x22, index);
    }
    void call(std::uint32_t index) {
        indexed(0x10, index);
    }
    void i32(std::int32_t value) {
        byte(0x41);
        signedLeb(value);
    }
    void i64(std::int64_t value) {
        byte(0x42);
        signedLeb(value);
    }
    void f64(double value) {
        std::uint64_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        byte(0x44);
        for (unsigned shift = 0; shift < 64; shift += 8)
            byte((bits >> shift) & 0xff);
    }
    void memory(std::uint8_t opcode, std::uint32_t alignment, std::uint32_t offset = 0) {
        byte(opcode);
        u32(alignment);
        u32(offset);
    }
    void block(std::uint8_t opcode = 0x02) {
        byte(opcode);
        byte(Void);
    }
    void endBlock() {
        byte(0x0b);
    }
};

struct Function {
    std::vector<std::uint8_t> params;
    std::uint8_t result = Void;
    std::vector<std::uint8_t> locals;
    Bytes code;

    std::uint32_t local(std::uint8_t type) {
        auto index = static_cast<std::uint32_t>(params.size() + locals.size());
        locals.push_back(type);
        return index;
    }
    Bytes body() const {
        Bytes contents;
        contents.u32(static_cast<std::uint32_t>(locals.size()));
        for (auto type : locals) {
            contents.u32(1);
            contents.byte(type);
        }
        contents.append(code);
        contents.endBlock();
        Bytes encoded;
        encoded.u32(static_cast<std::uint32_t>(contents.size()));
        encoded.append(contents);
        return encoded;
    }
};

} // namespace imp::wasm
