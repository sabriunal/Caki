// Reads YAML with libyaml and the YAML 1.2 core schema.
//
// The rules of YAML 1.1 turn `on` and `yes` into booleans and `2024-01-01` into
// a date. flatpak-builder treats these as plain strings as well.

#include "yaml.h"

#include <yaml.h>

#include <QHash>
#include <QRegularExpression>

#include <charconv>
#include <cmath>
#include <deque>

namespace caki::yaml {
namespace {

using json::Value;

constexpr auto TagPrefix = "tag:yaml.org,2002:"_L1;

struct Node {
    enum Kind { Scalar, Sequence, Mapping };

    Kind kind;
    QString tag; // without the prefix if it is a standard one
    QString text; // of a scalar
    std::vector<Node *> items; // of a mapping: keys and values in turn
    yaml_mark_t mark;
    bool flattened = false;
    bool checked = false;
    bool active = false;
};

[[noreturn]] void fail(const QString &message, const yaml_mark_t &mark)
{
    throw ToolError(message, int(mark.line) + 1, int(mark.column) + 1);
}

/// The tag of a plain scalar
QString resolve(const QString &text)
{
    static const QRegularExpression integer(uR"(\A(?:[-+]?[0-9]+|0o[0-7]+|0x[0-9a-fA-F]+)\z)"_s);
    static const QRegularExpression real(
        uR"(\A(?:[-+]?(?:\.[0-9]+|[0-9]+(?:\.[0-9]*)?)(?:[eE][-+]?[0-9]+)?|[-+]?\.(?:inf|Inf|INF)|\.(?:nan|NaN|NAN))\z)"_s);
    static const QSet<QString> booleans{u"true"_s, u"True"_s, u"TRUE"_s, u"false"_s, u"False"_s, u"FALSE"_s};
    static const QSet<QString> nulls{u""_s, u"~"_s, u"null"_s, u"Null"_s, u"NULL"_s};

    if (nulls.contains(text)) {
        return u"null"_s;
    }
    if (booleans.contains(text)) {
        return u"bool"_s;
    }
    if (text == "<<"_L1) {
        return u"merge"_s;
    }
    if (QStringView(u"-+.0123456789").contains(text[0])) {
        if (integer.match(text).hasMatch()) {
            return u"int"_s;
        }
        if (real.match(text).hasMatch()) {
            return u"float"_s;
        }
    }
    return u"str"_s;
}

/// Builds the nodes of the documents from the events of libyaml.
class Composer
{
public:
    explicit Composer(const QString &text)
        : m_text(text)
        , m_data(text.toUtf8())
    {
        yaml_parser_initialize(&m_parser);
        yaml_parser_set_encoding(&m_parser, YAML_UTF8_ENCODING);
        yaml_parser_set_input_string(&m_parser, reinterpret_cast<const unsigned char *>(m_data.constData()), m_data.size());
        next(); // start of the stream
    }

    ~Composer()
    {
        yaml_event_delete(&m_event);
        yaml_parser_delete(&m_parser);
    }

    Q_DISABLE_COPY_MOVE(Composer)

    /// The root of the next document, or null at the end
    Node *document()
    {
        next();
        if (m_event.type == YAML_STREAM_END_EVENT) {
            return nullptr;
        }
        m_anchors.clear();
        next();
        Node *root = node(0);
        next(); // end of the document
        return root;
    }

private:
    void next()
    {
        yaml_event_delete(&m_event);
        if (yaml_parser_parse(&m_parser, &m_event)) {
            return;
        }
        if (m_parser.error == YAML_READER_ERROR) {
            const qsizetype offset = QString::fromUtf8(m_data.first(qMin(qsizetype(m_parser.problem_offset), m_data.size()))).size();
            throw ToolError(_("Character not allowed in YAML"), m_text, offset);
        }
        if (m_parser.error == YAML_MEMORY_ERROR) {
            throw std::bad_alloc();
        }
        QStringList parts{QString::fromUtf8(m_parser.context), QString::fromUtf8(m_parser.problem)};
        parts.removeAll(QString());
        fail(parts.join(": "_L1), m_parser.problem_mark);
    }

    static QString tagName(const yaml_char_t *tag, const QString &implicit)
    {
        const QString name = QString::fromUtf8(reinterpret_cast<const char *>(tag));
        return name.isEmpty() || name == "!"_L1 ? implicit : name.startsWith(TagPrefix) ? name.sliced(TagPrefix.size()) : name;
    }

    Node *create(Node::Kind kind, const yaml_char_t *anchor)
    {
        Node &node = m_nodes.emplace_back(Node{.kind = kind, .tag = {}, .text = {}, .items = {}, .mark = m_event.start_mark});
        if (anchor) {
            m_anchors[reinterpret_cast<const char *>(anchor)] = &node;
        }
        return &node;
    }

    Node *node(int depth)
    {
        if (depth > json::MaxDepth) {
            json::throwTooDeep();
        }
        switch (m_event.type) {
        case YAML_ALIAS_EVENT: {
            const char *name = reinterpret_cast<const char *>(m_event.data.alias.anchor);
            Node *target = m_anchors.value(name);
            if (!target) {
                fail(u"found undefined alias '%1'"_s.arg(QString::fromUtf8(name)), m_event.start_mark);
            }
            return target;
        }
        case YAML_SCALAR_EVENT: {
            const auto &scalar = m_event.data.scalar;
            Node *result = create(Node::Scalar, scalar.anchor);
            result->text = QString::fromUtf8(reinterpret_cast<const char *>(scalar.value), scalar.length);
            result->tag = scalar.plain_implicit ? resolve(result->text) : tagName(scalar.tag, u"str"_s);
            return result;
        }
        case YAML_SEQUENCE_START_EVENT: {
            Node *result = create(Node::Sequence, m_event.data.sequence_start.anchor);
            result->tag = tagName(m_event.data.sequence_start.tag, u"seq"_s);
            children(result, YAML_SEQUENCE_END_EVENT, depth);
            return result;
        }
        default: {
            Node *result = create(Node::Mapping, m_event.data.mapping_start.anchor);
            result->tag = tagName(m_event.data.mapping_start.tag, u"map"_s);
            children(result, YAML_MAPPING_END_EVENT, depth);
            return result;
        }
        }
    }

    void children(Node *parent, yaml_event_type_t end, int depth)
    {
        for (next(); m_event.type != end; next()) {
            parent->items.push_back(node(depth + 1));
        }
    }

    const QString &m_text;
    const QByteArray m_data;
    yaml_parser_t m_parser;
    yaml_event_t m_event{};
    std::deque<Node> m_nodes; // keeps the addresses
    QHash<QByteArray, Node *> m_anchors;
};

QString toDecimal(QStringView digits, int base)
{
    // Schoolbook arithmetic, since these numbers can be longer than 64 bits.
    std::vector<int> decimal{0}; // the last digit first
    for (const QChar c : digits) {
        int carry = QStringView(&c, 1).toInt(nullptr, 16);
        for (int &digit : decimal) {
            carry += digit * base;
            digit = carry % 10;
            carry /= 10;
        }
        while (carry) {
            decimal.push_back(carry % 10);
            carry /= 10;
        }
    }
    QString result;
    for (auto digit = decimal.rbegin(); digit != decimal.rend(); ++digit) {
        result += QChar(u'0' + *digit);
    }
    return result;
}

/// The shortest spelling that is read as the same number
QString spell(double number)
{
    char buffer[400];
    const double size = std::abs(number);
    const auto format = size != 0 && (size < 1e-4 || size >= 1e16) ? std::chars_format::scientific : std::chars_format::fixed;
    const auto end = std::to_chars(buffer, buffer + sizeof buffer, number, format).ptr;
    QString text = QString::fromLatin1(buffer, end - buffer);
    if (format == std::chars_format::fixed && !text.contains(u'.')) {
        text += ".0"_L1;
    }
    return text;
}

class Converter
{
public:
    Converter(QList<Diagnostic> &warnings, int maxNodes)
        : m_warnings(warnings)
        , m_maxNodes(maxNodes)
    {
    }

    Value convert(Node *node, int depth = 0)
    {
        if (++m_count > m_maxNodes) {
            fail(_("The document grows too large when aliases are expanded"), node->mark);
        }
        if (depth > json::MaxDepth) {
            json::throwTooDeep();
        }
        if (node->kind == Node::Scalar) {
            return scalar(node);
        }
        if (node->active) {
            fail(_("A self-referencing structure cannot be converted to JSON"), node->mark);
        }
        node->active = true;
        Value result;
        if (node->kind == Node::Sequence) {
            expect(node, {"seq"_L1});
            result.type = Value::Array;
            for (Node *child : node->items) {
                result.items.push_back(convert(child, depth + 1));
            }
        } else {
            expect(node, {"map"_L1});
            result = mapping(node, depth);
        }
        node->active = false;
        return result;
    }

private:
    static void expect(const Node *node, std::initializer_list<QLatin1StringView> tags)
    {
        if (std::ranges::find(tags, node->tag) == tags.end()) {
            const QString tag = node->tag.startsWith(u'!') || node->tag.contains(u':') ? node->tag : TagPrefix + node->tag;
            fail(_("YAML tag without a JSON equivalent: {tag}").replace("{tag}"_L1, tag), node->mark);
        }
    }

    static const QString &key(const Node *node)
    {
        if (node->kind != Node::Scalar) {
            fail(_("A JSON key cannot be a list or a mapping"), node->mark);
        }
        return node->text;
    }

    void checkDuplicates(Node *node)
    {
        if (node->checked) {
            return;
        }
        node->checked = true;
        QSet<QString> seen;
        for (size_t i = 0; i < node->items.size(); i += 2) {
            const Node *item = node->items[i];
            if (item->tag == "merge"_L1) {
                continue;
            }
            const QString &name = key(item);
            if (seen.contains(name)) {
                const QString message = _("Duplicate key, last value used: {key}").replace("{key}"_L1, u'\'' + name + u'\'');
                m_warnings.append({Severity::Warning, message, int(item->mark.line) + 1, int(item->mark.column) + 1});
            }
            seen.insert(name);
        }
    }

    /// Expands the "<<" keys of a mapping.
    void flatten(Node *node, int depth = 0)
    {
        if (node->flattened) {
            return;
        }
        if (depth > json::MaxDepth) {
            json::throwTooDeep();
        }
        node->flattened = true;
        Node *source = nullptr;
        std::vector<Node *> own;
        for (size_t i = 0; i < node->items.size(); i += 2) {
            if (node->items[i]->tag == "merge"_L1) {
                source = node->items[i + 1];
            } else {
                own.insert(own.end(), {node->items[i], node->items[i + 1]});
            }
        }
        if (!source) {
            return;
        }
        node->items = own;

        std::vector<Node *> merged;
        const auto merge = [&](Node *from) {
            if (from->kind != Node::Mapping) {
                fail(u"while constructing a mapping: expected a mapping for merging"_s, from->mark);
            }
            flatten(from, depth + 1);
            m_count += int(from->items.size() / 2);
            if (m_count > m_maxNodes) {
                fail(_("The document grows too large when aliases are expanded"), from->mark);
            }
            merged.insert(merged.end(), from->items.begin(), from->items.end());
        };
        if (source->kind == Node::Sequence) {
            // Earlier ones win, and later values replace earlier ones below.
            for (auto item = source->items.rbegin(); item != source->items.rend(); ++item) {
                merge(*item);
            }
        } else {
            merge(source);
        }
        merged.insert(merged.end(), node->items.begin(), node->items.end());
        node->items = std::move(merged);
    }

    Value mapping(Node *node, int depth)
    {
        checkDuplicates(node);
        flatten(node);
        Value result{.type = Value::Object};
        QHash<QString, size_t> places;
        for (size_t i = 0; i < node->items.size(); i += 2) {
            const QString &name = key(node->items[i]);
            Value value = convert(node->items[i + 1], depth + 1);
            if (const auto place = places.constFind(name); place != places.cend()) {
                result.members[*place].value = std::move(value);
            } else {
                places.insert(name, result.members.size());
                result.members.push_back({name, std::move(value)});
            }
        }
        return result;
    }

    static Value scalar(const Node *node)
    {
        static const QRegularExpression jsonNumber(uR"(\A-?(?:0|[1-9][0-9]*)(?:\.[0-9]+)?(?:[eE][-+]?[0-9]+)?\z)"_s);

        expect(node, {"str"_L1, "null"_L1, "bool"_L1, "int"_L1, "float"_L1});
        const QString &text = node->text;
        if (node->tag == "str"_L1) {
            return {.type = Value::String, .text = text};
        }
        if (node->tag == "null"_L1) {
            return {};
        }
        if (node->tag == "bool"_L1) {
            return {.type = Value::Bool, .boolean = text.compare("true"_L1, Qt::CaseInsensitive) == 0};
        }
        if (jsonNumber.match(text).hasMatch()) {
            return {.type = Value::Number, .text = text};
        }
        const QString resolved = resolve(text);
        if (node->tag == "int"_L1 && resolved == "int"_L1 && text.size() < 4000) {
            if (text.startsWith("0x"_L1) || text.startsWith("0o"_L1)) {
                return {.type = Value::Number, .text = toDecimal(QStringView(text).sliced(2), text[1] == u'x' ? 16 : 8)};
            }
            QStringView digits = text;
            const bool negative = digits.startsWith(u'-');
            while (digits.size() > 1 && QStringView(u"+-0").contains(digits[0])) {
                digits = digits.sliced(1);
            }
            return {.type = Value::Number, .text = (negative && digits != "0"_L1 ? u"-"_s : QString()) + digits};
        }
        bool ok = false;
        const double number = text.toDouble(&ok);
        if (node->tag != "float"_L1 || !ok || !std::isfinite(number)) {
            fail(_("Number without a JSON equivalent: {number}").replace("{number}"_L1, text), node->mark);
        }
        return {.type = Value::Number, .text = spell(number)};
    }

    QList<Diagnostic> &m_warnings;
    const int m_maxNodes;
    int m_count = 0;
};

} // namespace

Value parse(const QString &text, QList<Diagnostic> &warnings, int maxNodes)
{
    requireValidUnicode(text);
    Composer composer(text);
    QList<Diagnostic> found;
    Converter converter(found, maxNodes);
    std::vector<Value> documents;
    while (Node *root = composer.document()) {
        documents.push_back(converter.convert(root));
    }
    if (documents.size() > 1) {
        const int count = int(documents.size());
        const QString message =
            ngettext("{count} YAML document was combined into a single JSON array", "{count} YAML documents were combined into a single JSON array", count);
        warnings.append({Severity::Warning, QString(message).replace("{count}"_L1, QString::number(count))});
    }
    warnings += found;
    if (documents.size() == 1) {
        return documents[0];
    }
    return documents.empty() ? Value{} : Value{.type = Value::Array, .items = std::move(documents)};
}

} // namespace caki::yaml
