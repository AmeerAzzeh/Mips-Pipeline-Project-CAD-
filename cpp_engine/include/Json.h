// Minimal JSON value + serializer used to report simulation results to the
// Python backend. Only what the engine needs: build a tree, dump it.
#pragma once
#include <string>
#include <vector>
#include <utility>
#include <cstdio>

namespace mips {

class Json {
public:
    enum class Type { Null, Bool, Int, Double, String, Array, Object };

    Json() : type_(Type::Null) {}
    Json(bool b) : type_(Type::Bool), b_(b) {}
    Json(int v) : type_(Type::Int), i_(v) {}
    Json(long v) : type_(Type::Int), i_(v) {}
    Json(long long v) : type_(Type::Int), i_(v) {}
    Json(unsigned v) : type_(Type::Int), i_(static_cast<long long>(v)) {}
    Json(unsigned long v) : type_(Type::Int), i_(static_cast<long long>(v)) {}
    Json(unsigned long long v) : type_(Type::Int), i_(static_cast<long long>(v)) {}
    Json(double v) : type_(Type::Double), d_(v) {}
    Json(const char* s) : type_(Type::String), s_(s) {}
    Json(std::string s) : type_(Type::String), s_(std::move(s)) {}

    static Json array() { Json j; j.type_ = Type::Array; return j; }
    static Json object() { Json j; j.type_ = Type::Object; return j; }

    Json& push(Json v) { arr_.push_back(std::move(v)); return *this; }
    Json& set(const std::string& key, Json v) {
        obj_.emplace_back(key, std::move(v));
        return *this;
    }
    size_t size() const { return type_ == Type::Array ? arr_.size() : obj_.size(); }

    std::string dump() const {
        std::string out;
        out.reserve(1024);
        write(out);
        return out;
    }

private:
    Type type_;
    bool b_ = false;
    long long i_ = 0;
    double d_ = 0.0;
    std::string s_;
    std::vector<Json> arr_;
    std::vector<std::pair<std::string, Json>> obj_;

    static void writeString(std::string& out, const std::string& s) {
        out += '"';
        for (unsigned char c : s) {
            switch (c) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20) {
                        static const char* hex = "0123456789abcdef";
                        out += "\\u00";
                        out += hex[c >> 4];
                        out += hex[c & 15];
                    } else {
                        out += static_cast<char>(c);
                    }
            }
        }
        out += '"';
    }

    void write(std::string& out) const {
        switch (type_) {
            case Type::Null: out += "null"; break;
            case Type::Bool: out += b_ ? "true" : "false"; break;
            case Type::Int: out += std::to_string(i_); break;
            case Type::Double: {
                char buf[64];
                std::snprintf(buf, sizeof(buf), "%.6g", d_);
                out += buf;
                break;
            }
            case Type::String: writeString(out, s_); break;
            case Type::Array: {
                out += '[';
                for (size_t k = 0; k < arr_.size(); ++k) {
                    if (k) out += ',';
                    arr_[k].write(out);
                }
                out += ']';
                break;
            }
            case Type::Object: {
                out += '{';
                for (size_t k = 0; k < obj_.size(); ++k) {
                    if (k) out += ',';
                    writeString(out, obj_[k].first);
                    out += ':';
                    obj_[k].second.write(out);
                }
                out += '}';
                break;
            }
        }
    }
};

}  // namespace mips
