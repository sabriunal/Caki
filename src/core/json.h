// Lossless JSON reading and writing.
//
// QJsonDocument swallows duplicate keys, sorts them and turns 1.10 into 1.1. A
// formatter must not change data, so objects are kept as lists of members and
// numbers keep their original spelling.
#pragma once

#include "tool.h"

namespace caki::json {

struct Member;

struct Value {
    enum Type { Null, Bool, Number, String, Array, Object };

    Type type = Null;
    bool boolean = false;
    QString text = {}; // of a number or string
    std::vector<Value> items = {};
    std::vector<Member> members = {}; // in their order, with duplicate keys
};

struct Member {
    QString key;
    Value value;
};

/// Deeper documents are refused, since they are read recursively.
constexpr int MaxDepth = 1000;
[[noreturn]] void throwTooDeep();

/// Replaces /* */ and // comments with spaces, so that positions stay correct.
/// Tells about each of them in `removed`.
QString stripComments(const QString &text, QList<Diagnostic> &removed);

/// Duplicate keys are reported as warnings.
Value parse(const QString &text, QList<Diagnostic> &warnings);

struct Style {
    // Nothing: a single line without spaces
    std::optional<QString> indent = u"    "_s;
    bool sortKeys = false;
    bool asciiOnly = false;
};
QString dump(const Value &value, const Style &style);

} // namespace caki::json
