#include "xml.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <libxml/parser.h>
#include <libxml/relaxng.h>
#include <libxml/valid.h>
#include <libxml/xmlsave.h>
#include <libxml/xmlschemas.h>

namespace caki::xml {
namespace {

template<auto Free>
struct Deleter {
    void operator()(auto *pointer) const
    {
        Free(pointer);
    }
};
using Document = std::unique_ptr<xmlDoc, Deleter<xmlFreeDoc>>;
using ParserContext = std::unique_ptr<xmlParserCtxt, Deleter<xmlFreeParserCtxt>>;

// No external entities or network: a pasted document must not read files.
constexpr int ParseOptions = XML_PARSE_NONET | XML_PARSE_COMPACT | XML_PARSE_BIG_LINES;

const xmlChar *chars(const char *text)
{
    return reinterpret_cast<const xmlChar *>(text);
}

/// Collects what libxml2 reports in this thread.
class ErrorLog
{
public:
    ErrorLog()
    {
        xmlSetStructuredErrorFunc(this, [](void *log, const xmlError *error) {
            const Diagnostic item{Severity::Error, QString::fromUtf8(error->message).trimmed(), qMax(error->line, 0), qMax(error->int2, 0)};
            auto &found = static_cast<ErrorLog *>(log)->m_found;
            if (!found.contains(item)) {
                found.append(item);
            }
        });
    }

    ~ErrorLog()
    {
        xmlSetStructuredErrorFunc(nullptr, nullptr);
    }

    Q_DISABLE_COPY_MOVE(ErrorLog)

    QList<Diagnostic> found() const
    {
        if (m_found.isEmpty()) {
            return {Diagnostic{Severity::Error, u"libxml2"_s}};
        }
        return m_found;
    }

private:
    QList<Diagnostic> m_found;
};

Document parse(const QString &text)
{
    requireValidUnicode(text);
    const QByteArray data = text.toUtf8();
    ErrorLog log;
    ParserContext context(xmlNewParserCtxt());
    // The text is decoded already, so the encoding overrides the declaration.
    Document document(xmlCtxtReadMemory(context.get(), data.constData(), int(data.size()), nullptr, "UTF-8", ParseOptions));
    if (!document || !context->wellFormed || !context->nsWellFormed) {
        throw ToolError(log.found());
    }
    return document;
}

QString withoutBom(const QString &text)
{
    qsizetype start = 0;
    while (start < text.size() && text[start] == QChar::ByteOrderMark) {
        ++start;
    }
    return text.sliced(start);
}

bool isBlank(const xmlNode *node)
{
    // Only these four are XML whitespace; a no-break space (U+00A0) is content.
    return node->type == XML_TEXT_NODE && (!node->content || strspn(reinterpret_cast<const char *>(node->content), " \t\r\n") == strlen(reinterpret_cast<const char *>(node->content)));
}

/// Whitespace is significant in mixed content (<p>a <b>c</b></p>) and under
/// xml:space="preserve", so those are left alone.
void indent(xmlNode *element, const std::optional<QByteArray> &unit, int level = 0)
{
    xmlChar *space = xmlGetNsProp(element, chars("space"), XML_XML_NAMESPACE);
    const bool preserve = xmlStrEqual(space, chars("preserve"));
    xmlFree(space);
    if (preserve) {
        return;
    }
    std::vector<xmlNode *> children;
    std::vector<xmlNode *> blanks;
    for (xmlNode *child = element->children; child; child = child->next) {
        if (isBlank(child)) {
            blanks.push_back(child);
        } else if (child->type == XML_TEXT_NODE || child->type == XML_CDATA_SECTION_NODE || child->type == XML_ENTITY_REF_NODE) {
            return;
        } else {
            children.push_back(child);
        }
    }
    if (children.empty()) {
        return;
    }
    for (xmlNode *blank : blanks) {
        xmlUnlinkNode(blank);
        xmlFreeNode(blank);
    }
    const auto lineBreak = [&](int depth) {
        return xmlNewDocText(element->doc, chars(("\n" + unit->repeated(depth)).constData()));
    };
    for (xmlNode *child : children) {
        if (unit) {
            xmlAddPrevSibling(child, lineBreak(level + 1));
        }
        if (child->type == XML_ELEMENT_NODE) {
            indent(child, unit, level + 1);
        }
    }
    if (unit) {
        xmlAddNextSibling(children.back(), lineBreak(level));
    }
}

QString serialize(xmlNode *node)
{
    xmlBuffer *buffer = xmlBufferCreate();
    xmlSaveCtxt *context = xmlSaveToBuffer(buffer, "UTF-8", XML_SAVE_NO_DECL | XML_SAVE_NO_XHTML | XML_SAVE_AS_XML);
    xmlSaveTree(context, node);
    xmlSaveClose(context);
    const QString text = QString::fromUtf8(reinterpret_cast<const char *>(xmlBufferContent(buffer)), xmlBufferLength(buffer));
    xmlBufferFree(buffer);
    return text;
}

[[noreturn]] void failInvalid(const ErrorLog &log)
{
    throw ToolError(_("Invalid schema: {error}").replace("{error}"_L1, log.found().first().message));
}

} // namespace

QString format(const QString &original, const std::optional<QString> &unit, const Arrange &arrange)
{
    static const QRegularExpression declarationPattern(uR"(\A\s*(<\?xml\s.*?\?>))"_s, QRegularExpression::DotMatchesEverythingOption);

    QString text = withoutBom(original);
    const QString declaration = declarationPattern.match(text).captured(1);
    if (!declaration.isEmpty()) {
        text = text.sliced(text.indexOf(u'<'));
    }
    const Document document = parse(text);
    xmlNode *root = xmlDocGetRootElement(document.get());
    const std::vector<xmlNode *> starts = arrange ? arrange(root) : std::vector<xmlNode *>();
    indent(root, unit ? std::optional(unit->toUtf8()) : std::nullopt);
    for (xmlNode *start : starts) {
        if (unit && start->prev && isBlank(start->prev)) {
            xmlAddPrevSibling(start->prev, xmlNewDocText(document.get(), chars("\n")));
        }
    }
    // Comments and processing instructions outside the root get their own lines.
    QStringList parts;
    for (xmlNode *node = document->children; node; node = node->next) {
        parts.append(serialize(node).trimmed());
    }
    return declaration + (!declaration.isEmpty() && unit ? "\n"_L1 : ""_L1) + parts.join(u'\n') + u'\n';
}

QList<Diagnostic> validate(const QString &text, const QString &schemaPath)
{
    const Document document = parse(withoutBom(text));
    if (schemaPath.isEmpty()) {
        return {};
    }
    QFile file(schemaPath);
    if (!file.open(QIODevice::ReadOnly)) {
        throw ToolError(_("Could not read the schema: {error}").replace("{error}"_L1, file.errorString()));
    }
    file.close();

    const QByteArray path = QFile::encodeName(schemaPath);
    const QString suffix = QFileInfo(schemaPath).suffix().toLower();
    ErrorLog schemaLog;

    if (suffix == "dtd"_L1) {
        const std::unique_ptr<xmlDtd, Deleter<xmlFreeDtd>> schema(xmlParseDTD(nullptr, chars(path.constData())));
        if (!schema) {
            failInvalid(schemaLog);
        }
        const std::unique_ptr<xmlValidCtxt, Deleter<xmlFreeValidCtxt>> context(xmlNewValidCtxt());
        const ErrorLog log;
        return xmlValidateDtd(context.get(), document.get(), schema.get()) == 1 ? QList<Diagnostic>{} : log.found();
    }

    const Document source(xmlReadFile(path.constData(), nullptr, XML_PARSE_NONET));
    if (!source) {
        failInvalid(schemaLog);
    }
    if (suffix == "rng"_L1) {
        const std::unique_ptr<xmlRelaxNGParserCtxt, Deleter<xmlRelaxNGFreeParserCtxt>> parser(xmlRelaxNGNewDocParserCtxt(source.get()));
        const std::unique_ptr<xmlRelaxNG, Deleter<xmlRelaxNGFree>> schema(xmlRelaxNGParse(parser.get()));
        if (!schema) {
            failInvalid(schemaLog);
        }
        const std::unique_ptr<xmlRelaxNGValidCtxt, Deleter<xmlRelaxNGFreeValidCtxt>> context(xmlRelaxNGNewValidCtxt(schema.get()));
        const ErrorLog log;
        return xmlRelaxNGValidateDoc(context.get(), document.get()) == 0 ? QList<Diagnostic>{} : log.found();
    }
    const std::unique_ptr<xmlSchemaParserCtxt, Deleter<xmlSchemaFreeParserCtxt>> parser(xmlSchemaNewDocParserCtxt(source.get()));
    const std::unique_ptr<xmlSchema, Deleter<xmlSchemaFree>> schema(xmlSchemaParse(parser.get()));
    if (!schema) {
        failInvalid(schemaLog);
    }
    const std::unique_ptr<xmlSchemaValidCtxt, Deleter<xmlSchemaFreeValidCtxt>> context(xmlSchemaNewValidCtxt(schema.get()));
    const ErrorLog log;
    return xmlSchemaValidateDoc(context.get(), document.get()) == 0 ? QList<Diagnostic>{} : log.found();
}

} // namespace caki::xml
