#include "metainfo.h"

#include "xml.h"

#include <QRegularExpression>
#include <QUrl>

#include <libxml/tree.h>

#include <algorithm>
#include <map>

namespace caki::metainfo {
namespace {

// Tags are sorted by group and then by their place in it; there is a blank line
// between the groups. "url:" has the type of the address behind it.
const std::vector<QStringList> &groups()
{
    static const std::vector<QStringList> list{
        {u"id"_s},
        {u"metadata_license"_s, u"project_license"_s},
        {u"name"_s, u"summary"_s},
        {u"developer"_s},
        {u"url:homepage"_s, u"url:bugtracker"_s, u"url:vcs-browser"_s, u"url"_s, u"launchable"_s, u"content_rating"_s, u"translation"_s},
        // Everything else, of which these come first
        {u"name_variant_suffix"_s, u"icon"_s, u"categories"_s, u"keywords"_s, u"project_group"_s, u"compulsory_for_desktop"_s},
        {u"branding"_s},
        {u"provides"_s, u"requires"_s, u"recommends"_s, u"supports"_s, u"extends"_s, u"suggests"_s, u"replaces"_s},
        {}, // unknown
        {u"description"_s},
        {u"screenshots"_s},
        {u"releases"_s},
    };
    return list;
}

using Weight = std::pair<int, int>; // group and place in it

const xmlChar *chars(const char *text)
{
    return reinterpret_cast<const xmlChar *>(text);
}

QString attribute(const xmlNode *element, const char *name)
{
    xmlChar *value = xmlGetNoNsProp(element, chars(name));
    const QString text = QString::fromUtf8(reinterpret_cast<const char *>(value));
    xmlFree(value);
    return text;
}

QString contentOf(const xmlNode *element)
{
    xmlChar *value = xmlNodeGetContent(element);
    const QString text = QString::fromUtf8(reinterpret_cast<const char *>(value));
    xmlFree(value);
    return text.trimmed();
}

/// Templates for intltool have an underscore before the names of some tags.
QString tagOf(const xmlNode *element)
{
    const QString name = QString::fromUtf8(reinterpret_cast<const char *>(element->name));
    return name.startsWith(u'_') ? name.sliced(1) : name;
}

Weight weightOf(const xmlNode *element)
{
    static const std::map<QString, Weight> weights = [] {
        std::map<QString, Weight> found;
        for (int group = 0; const QStringList &tags : groups()) {
            for (int place = 0; const QString &tag : tags) {
                found[tag] = {group, place++};
            }
            if (tags.isEmpty()) {
                found[QString()] = {group, 0};
            }
            ++group;
        }
        return found;
    }();
    const QString tag = tagOf(element);
    if (tag == "url"_L1) {
        const auto url = weights.find("url:"_L1 + attribute(element, "type"));
        return url != weights.end() ? url->second : weights.at(tag);
    }
    const auto weight = weights.find(tag);
    return weight != weights.end() ? weight->second : weights.at(QString());
}

int lineBreaksIn(const xmlNode *node)
{
    return node && node->type == XML_TEXT_NODE ? int(contentOf(node).isEmpty() ? std::ranges::count(std::string_view(reinterpret_cast<const char *>(node->content)), '\n') : 0) : 0;
}

/// An element of the component with the comments that belong to it
struct Block {
    std::vector<xmlNode *> nodes;
    Weight weight;
};

/// All tags of the component, by name
std::vector<xmlNode *> elementsOf(const xmlNode *root, QLatin1StringView tag = {})
{
    std::vector<xmlNode *> found;
    for (xmlNode *node = root->children; node; node = node->next) {
        if (node->type == XML_ELEMENT_NODE && (tag.isEmpty() || tagOf(node) == tag)) {
            found.push_back(node);
        }
    }
    return found;
}

void requireComponent(const xmlNode *root)
{
    if (tagOf(root) != "component"_L1 && tagOf(root) != "application"_L1) {
        throw ToolError(_("This is not a metainfo file: the outer tag must be <component>"), int(xmlGetLineNo(root)));
    }
    for (const xmlNode *node = root->children; node; node = node->next) {
        const bool isText = node->type == XML_TEXT_NODE || node->type == XML_CDATA_SECTION_NODE;
        if ((isText && !contentOf(node).isEmpty()) || node->type == XML_ENTITY_REF_NODE) {
            const QString text = contentOf(node).section(u'\n', 0, 0).left(40);
            // The line of a text is that of its end.
            throw ToolError(_("There is text outside of the tags: {text}").replace("{text}"_L1, text), int(xmlGetLineNo(node->prev ? node->prev : root)));
        }
    }
}

/// "org.example" for https://www.example.org/, "io.github.user" for a page of GitHub
QString idOfSite(const QUrl &url)
{
    QStringList parts = url.host().split(u'.', Qt::SkipEmptyParts);
    if (parts.size() > 2 && parts.first() == "www"_L1) {
        parts.removeFirst();
    }
    if (parts.size() < 2) {
        return {};
    }
    std::ranges::reverse(parts);
    const QString id = parts.join(u'.');
    if (id == "com.github"_L1 || id == "com.gitlab"_L1) {
        const QString user = url.path().section(u'/', 1, 1).toLower();
        return user.isEmpty() ? QString() : "io."_L1 + parts.last() + u'.' + user;
    }
    return id;
}

/// The id of the application without its last part, or else that of its homepage
QString developerId(const xmlNode *root)
{
    const std::vector<xmlNode *> ids = elementsOf(root, "id"_L1);
    QString id = ids.empty() ? QString() : contentOf(ids.front());
    if (id.endsWith(".desktop"_L1) && id.count(u'.') > 2) {
        id.chop(8); // but not of "org.telegram.desktop"
    }
    if (id.count(u'.') >= 2) {
        return id.section(u'.', 0, -2);
    }
    for (const xmlNode *url : elementsOf(root, "url"_L1)) {
        if (attribute(url, "type") == "homepage"_L1) {
            return idOfSite(QUrl(contentOf(url)));
        }
    }
    return {};
}

bool hasOnlyText(const xmlNode *element)
{
    for (const xmlNode *node = element->children; node; node = node->next) {
        if (node->type != XML_TEXT_NODE && node->type != XML_CDATA_SECTION_NODE) {
            return false;
        }
    }
    return !contentOf(element).isEmpty();
}

void setText(xmlNode *element, const QString &text)
{
    xmlNodeSetContent(element, nullptr);
    xmlNodeAddContent(element, chars(text.toUtf8().constData()));
}

/// Puts what is in the element into a new one, its only child.
xmlNode *wrapContent(xmlNode *element, const char *tag)
{
    xmlNode *child = xmlNewDocNode(element->doc, nullptr, chars(tag), nullptr);
    setText(child, contentOf(element));
    xmlNodeSetContent(element, nullptr);
    return xmlAddChild(element, child);
}

void removeAttribute(xmlNode *element, const char *name)
{
    if (xmlAttr *found = xmlHasProp(element, chars(name))) {
        xmlRemoveProp(found);
    }
}

/// Licenses as they were written before SPDX had "-or-later"
QString currentLicense(const QString &license)
{
    static const std::map<QString, QString> old{
        {u"CC0"_s, u"CC0-1.0"_s}, {u"CC-BY"_s, u"CC-BY-3.0"_s}, {u"CC-BY-SA"_s, u"CC-BY-SA-3.0"_s}, {u"GFDL"_s, u"GFDL-1.3"_s}};
    if (const auto found = old.find(license); found != old.end()) {
        return found->second;
    }
    static const QRegularExpression orLater(uR"(\b([AL]?GPL|GFDL)-?v?(\d)(\.\d)?\+(?![\w-]))"_s);
    QString current;
    qsizetype end = 0;
    for (const QRegularExpressionMatch &match : orLater.globalMatch(license)) {
        const QString minor = match.captured(3).isEmpty() ? u".0"_s : match.captured(3);
        current += QStringView(license).sliced(end, match.capturedStart() - end) + match.captured(1) + u'-' + match.captured(2) + minor + "-or-later"_L1;
        end = match.capturedEnd();
    }
    return current + QStringView(license).sliced(end);
}

/// Replaces what AppStream and AppData had in the past, but for <developer_name>.
/// Returns what was replaced. The id is left alone, even with ".desktop" at its
/// end: the specification asks to keep that of an existing application.
class Modernizer
{
public:
    explicit Modernizer(xmlNode *root)
        : m_root(root)
    {
    }

    QStringList run()
    {
        convertRoot();
        rename("licence"_L1, "metadata_license");
        rename("updatecontact"_L1, "update_contact");
        merge("metadata"_L1, "custom");
        for (xmlNode *types : elementsOf(m_root, "mimetypes"_L1)) {
            renameChildren(types);
        }
        for (xmlNode *provides : elementsOf(m_root, "provides"_L1)) {
            if (renameChildren(provides)) {
                note(u"<mimetype>"_s, u"<mediatype>"_s);
            }
        }
        merge("mimetypes"_L1, "provides");
        for (const QLatin1StringView tag : {"metadata_license"_L1, "project_license"_L1}) {
            for (xmlNode *element : elementsOf(m_root, tag)) {
                const QString license = contentOf(element);
                if (const QString current = currentLicense(license); hasOnlyText(element) && current != license) {
                    setText(element, current);
                    note(license, current);
                }
            }
        }
        convertBelow(m_root);
        addLaunchable();
        return m_changes;
    }

private:
    void note(const QString &from, const QString &to)
    {
        if (const QString change = from + u" → "_s + to; !m_changes.contains(change)) {
            m_changes.append(change);
        }
    }

    static QString inBrackets(const QString &tag) { return u'<' + tag + u'>'; }

    void setType(const QString &type)
    {
        // The older names of two types
        const QString current = type == "desktop"_L1 ? u"desktop-application"_s : type == "webapp"_L1 ? u"web-application"_s : type;
        if (current != attribute(m_root, "type")) {
            xmlSetProp(m_root, chars("type"), chars(current.toUtf8().constData()));
        }
    }

    void convertRoot()
    {
        QString type = attribute(m_root, "type");
        const QString before = type;
        for (xmlNode *id : elementsOf(m_root, "id"_L1)) {
            const QString ofId = attribute(id, "type");
            if (!ofId.isEmpty()) {
                type = type.isEmpty() ? ofId : type;
                removeAttribute(id, "type");
                note(u"<id type=\"%1\">"_s.arg(ofId), u"<id>"_s);
            }
        }
        if (tagOf(m_root) == "application"_L1) {
            xmlNodeSetName(m_root, chars("component"));
            setType(type.isEmpty() ? u"desktop"_s : type);
            note(u"<application>"_s, u"<component type=\"%1\">"_s.arg(attribute(m_root, "type")));
        } else if (!type.isEmpty()) {
            setType(type);
            if (const QString now = attribute(m_root, "type"); now != before) {
                note(before.isEmpty() ? u"<component>"_s : u"<component type=\"%1\">"_s.arg(before), u"<component type=\"%1\">"_s.arg(now));
            }
        }
    }

    /// Unless there is one with the current name already
    void rename(QLatin1StringView from, const char *to)
    {
        if (!elementsOf(m_root, QLatin1StringView(to)).empty()) {
            return;
        }
        for (xmlNode *element : elementsOf(m_root, from)) {
            xmlNodeSetName(element, chars(to));
            note(inBrackets(from), inBrackets(QLatin1StringView(to)));
        }
    }

    /// Moves the children into the element with the current name.
    void merge(QLatin1StringView from, const char *to)
    {
        for (xmlNode *element : elementsOf(m_root, from)) {
            const std::vector<xmlNode *> targets = elementsOf(m_root, QLatin1StringView(to));
            note(inBrackets(from), inBrackets(QLatin1StringView(to)));
            if (targets.empty()) {
                xmlNodeSetName(element, chars(to));
                continue;
            }
            while (xmlNode *child = element->children) {
                xmlUnlinkNode(child);
                const bool isKnown = child->type == XML_ELEMENT_NODE && std::ranges::any_of(elementsOf(targets.front()), [&](const xmlNode *other) {
                    return xmlStrEqual(other->name, child->name) && !child->properties && !other->properties && contentOf(other) == contentOf(child);
                });
                if (isKnown) {
                    xmlFreeNode(child);
                } else {
                    xmlAddChild(targets.front(), child);
                }
            }
            xmlUnlinkNode(element);
            xmlFreeNode(element);
        }
    }

    static bool renameChildren(xmlNode *element)
    {
        const std::vector<xmlNode *> types = elementsOf(element, "mimetype"_L1);
        for (xmlNode *type : types) {
            xmlNodeSetName(type, chars("mediatype"));
        }
        return !types.empty();
    }

    void convertBelow(xmlNode *parent)
    {
        for (xmlNode *element : elementsOf(parent)) {
            const QString translatable = attribute(element, "translatable");
            if (!translatable.isEmpty()) {
                if (attribute(element, "translate").isEmpty()) {
                    xmlNewProp(element, chars("translate"), chars(translatable.toUtf8().constData()));
                }
                removeAttribute(element, "translatable");
                note(u"translatable"_s, u"translate"_s);
            }
            const QString tag = tagOf(element);
            if (tag == "screenshot"_L1 && hasOnlyText(element)) {
                xmlNode *image = wrapContent(element, "image");
                for (const char *name : {"width", "height"}) {
                    if (const QString size = attribute(element, name); !size.isEmpty()) {
                        xmlNewProp(image, chars(name), chars(size.toUtf8().constData()));
                        removeAttribute(element, name);
                    }
                }
                note(u"<screenshot>…"_s, u"<screenshot><image>…"_s);
            } else if (tag == "description"_L1 && hasOnlyText(element)) {
                wrapContent(element, "p");
                note(u"<description>…"_s, u"<description><p>…"_s);
            }
            convertBelow(element);
        }
    }

    /// The id was the name of the desktop file before there was <launchable>.
    void addLaunchable()
    {
        const std::vector<xmlNode *> ids = elementsOf(m_root, "id"_L1);
        const QString id = ids.empty() ? QString() : contentOf(ids.front());
        if (attribute(m_root, "type") != "desktop-application"_L1 || !id.endsWith(".desktop"_L1) || !elementsOf(m_root, "launchable"_L1).empty()) {
            return;
        }
        xmlNode *launchable = xmlNewDocNode(m_root->doc, nullptr, chars("launchable"), nullptr);
        setText(launchable, id);
        xmlNewProp(launchable, chars("type"), chars("desktop-id"));
        xmlAddNextSibling(ids.front(), launchable);
        note(u"<id>"_s, u"<launchable type=\"desktop-id\">"_s);
    }

    xmlNode *m_root;
    QStringList m_changes;
};

void convertDeveloperName(xmlNode *root, QList<Diagnostic> &warnings)
{
    const std::vector<xmlNode *> names = elementsOf(root, "developer_name"_L1);
    if (names.empty()) {
        return;
    }
    if (!elementsOf(root, "developer"_L1).empty()) {
        for (xmlNode *name : names) {
            xmlUnlinkNode(name);
            xmlFreeNode(name);
        }
        warnings.append({Severity::Warning, _("The outdated <developer_name> was removed, because there is a <developer>")});
        return;
    }
    xmlNode *developer = xmlNewDocNode(root->doc, nullptr, chars("developer"), nullptr);
    const QString id = developerId(root);
    if (!id.isEmpty()) {
        xmlNewProp(developer, chars("id"), chars(id.toUtf8().constData()));
    }
    xmlAddPrevSibling(names.front(), developer);
    for (xmlNode *name : names) {
        // With their attributes, such as the language
        xmlNodeSetName(name, chars(name->name[0] == '_' ? "_name" : "name"));
        xmlUnlinkNode(name);
        xmlAddChild(developer, name);
    }
    warnings.append({Severity::Warning,
                     id.isEmpty() ? _("The outdated <developer_name> became <developer>, which still needs an id")
                                  : _("The outdated <developer_name> became <developer>. Check its id: {id}").replace("{id}"_L1, id)});
}

/// Whether there is no text, comment or tag with attributes in it
bool isEmpty(const xmlNode *element)
{
    for (const xmlNode *node = element->children; node; node = node->next) {
        if (node->type == XML_ELEMENT_NODE ? node->properties || !isEmpty(node) : node->type != XML_TEXT_NODE || !contentOf(node).isEmpty()) {
            return false;
        }
    }
    return true;
}

/// Removes empty descriptions, so that a release without notes is a single tag.
void cleanReleases(xmlNode *root, QList<Diagnostic> &warnings)
{
    int count = 0;
    for (xmlNode *releases : elementsOf(root, "releases"_L1)) {
        for (xmlNode *release : elementsOf(releases, "release"_L1)) {
            for (xmlNode *description : elementsOf(release, "description"_L1)) {
                if (isEmpty(description)) {
                    xmlUnlinkNode(description);
                    xmlFreeNode(description);
                    ++count;
                }
            }
            if (elementsOf(release).empty() && isEmpty(release)) {
                xmlNodeSetContent(release, nullptr); // the line breaks
            }
        }
    }
    if (count > 0) {
        warnings.append({Severity::Warning, _("Empty descriptions of releases were removed: {count}").replace("{count}"_L1, QString::number(count))});
    }
}

/// AppStream advises against several desktop files, and Flathub refuses them.
/// Which one is right is for the user to decide, unless they are the same.
void checkLaunchables(xmlNode *root, QList<Diagnostic> &warnings)
{
    QStringList known; // with their types
    QStringList desktopFiles;
    for (xmlNode *launchable : elementsOf(root, "launchable"_L1)) {
        const QString type = attribute(launchable, "type");
        const QString value = contentOf(launchable);
        if (known.contains(type + u' ' + value)) {
            xmlUnlinkNode(launchable);
            xmlFreeNode(launchable);
            warnings.append({Severity::Warning, _("A repeated <launchable> was removed: {id}").replace("{id}"_L1, value)});
            continue;
        }
        known.append(type + u' ' + value);
        if (type == "desktop-id"_L1) {
            desktopFiles.append(value);
        }
    }
    if (desktopFiles.size() < 2) {
        return;
    }
    const std::vector<xmlNode *> ids = elementsOf(root, "id"_L1);
    const QString id = ids.empty() ? QString() : contentOf(ids.front());
    QString best = desktopFiles.first();
    for (const QString &file : desktopFiles) {
        if (file == id || file == id + ".desktop"_L1) {
            best = file;
        }
    }
    warnings.append({Severity::Warning,
                     _("Flathub accepts only one <launchable>, but there are {count}. Keep the main one, probably {id}")
                         .replace("{count}"_L1, QString::number(desktopFiles.size()))
                         .replace("{id}"_L1, best)});
}

void checkRequired(const xmlNode *root, QList<Diagnostic> &warnings)
{
    const QString type = attribute(root, "type");
    const bool isDesktop = type == "desktop-application"_L1;
    QStringList required{u"id"_s, u"metadata_license"_s, u"name"_s, u"summary"_s};
    if (isDesktop || type == "console-application"_L1) {
        required = QStringList{u"id"_s, u"metadata_license"_s, u"project_license"_s, u"name"_s, u"summary"_s, u"developer"_s, u"url:homepage"_s};
        const std::vector<xmlNode *> licenses = elementsOf(root, "project_license"_L1);
        const bool isProprietary = !licenses.empty() && contentOf(licenses.front()).startsWith("LicenseRef-proprietary"_L1);
        if (!isProprietary) {
            required += {u"url:bugtracker"_s, u"url:vcs-browser"_s};
        }
        if (isDesktop) {
            required += u"launchable"_s;
        }
        required += {u"content_rating"_s, u"description"_s, u"screenshots"_s, u"releases"_s};
    }
    for (const xmlNode *element : elementsOf(root)) {
        const QString tag = tagOf(element);
        required.removeOne(tag == "url"_L1 ? "url:"_L1 + attribute(element, "type") : tag);
    }
    if (required.isEmpty()) {
        return;
    }
    for (QString &tag : required) {
        tag = tag.startsWith("url:"_L1) ? "<url type=\""_L1 + tag.sliced(4) + "\">"_L1 : u'<' + tag + u'>';
    }
    warnings.append({Severity::Warning, _("Required tags are missing: {tags}").replace("{tags}"_L1, required.join(", "_L1))});
}

/// Sorts the children of the component. Returns the nodes that begin a group.
std::vector<xmlNode *> arrange(xmlNode *root)
{
    std::vector<xmlNode *> top; // comments at the top, about the whole file
    std::vector<Block> blocks;
    std::vector<xmlNode *> waiting; // comments that belong to the next element
    std::vector<xmlNode *> blanks;
    for (xmlNode *node = root->children; node; node = node->next) {
        if (node->type == XML_TEXT_NODE) {
            blanks.push_back(node);
            if (blocks.empty() && lineBreaksIn(node) > 1) {
                top.insert(top.end(), waiting.begin(), waiting.end());
                waiting.clear();
            }
        } else if (node->type == XML_ELEMENT_NODE) {
            waiting.push_back(node);
            blocks.push_back({std::exchange(waiting, {}), weightOf(node)});
        } else if (!blocks.empty() && waiting.empty() && lineBreaksIn(node->prev) == 0) {
            // On the line of the element before it. It gets a line of its own, above.
            std::vector<xmlNode *> &nodes = blocks.back().nodes;
            nodes.insert(nodes.end() - 1, node);
        } else {
            waiting.push_back(node);
        }
    }
    std::ranges::stable_sort(blocks, {}, &Block::weight);

    for (xmlNode *blank : blanks) {
        xmlUnlinkNode(blank);
        xmlFreeNode(blank);
    }
    std::vector<xmlNode *> starts;
    const auto append = [&](const std::vector<xmlNode *> &nodes) {
        for (xmlNode *node : nodes) {
            xmlUnlinkNode(node);
            xmlAddChild(root, node);
        }
    };
    append(top);
    int group = top.empty() ? -1 : -2;
    for (const Block &block : blocks) {
        if (group != -1 && block.weight.first != group) {
            starts.push_back(block.nodes.front());
        }
        group = block.weight.first;
        append(block.nodes);
    }
    append(waiting); // at the end of the file
    return starts;
}

/// Breaks the lines of paragraphs and list items, where a line break is the same
/// as a space. In other tags, such as <summary>, it would be part of the text.
class Wrapper
{
public:
    Wrapper(const QString &unit, int width)
        : m_unit(unit)
        , m_width(width)
    {
    }

    void wrapBelow(xmlNode *parent, int level = 1, bool isDescription = false) const
    {
        for (xmlNode *element : elementsOf(parent)) {
            const QString tag = tagOf(element);
            if (isDescription && (tag == "p"_L1 || tag == "li"_L1)) {
                wrap(element, level);
            } else {
                wrapBelow(element, level + 1, isDescription || tag == "description"_L1);
            }
        }
    }

private:
    /// Texts and elements without a space between them
    struct Word {
        std::vector<xmlNode *> nodes;
        qsizetype length = 0;
    };

    static bool isSpace(QChar character)
    {
        // Not the no-break space
        return character == u' ' || character == u'\t' || character == u'\n' || character == u'\r';
    }

    static qsizetype lengthOf(const xmlNode *node)
    {
        xmlBuffer *buffer = xmlBufferCreate();
        xmlNodeDump(buffer, node->doc, const_cast<xmlNode *>(node), 0, 0);
        const qsizetype length = QString::fromUtf8(reinterpret_cast<const char *>(xmlBufferContent(buffer)), xmlBufferLength(buffer)).size();
        xmlBufferFree(buffer);
        return length;
    }

    /// Joins the lines in elements such as <em>, which are kept on one line.
    static void joinLines(xmlNode *element)
    {
        static const QRegularExpression lineBreak(uR"([ \t\r\n]*\n[ \t\r\n]*)"_s);
        for (xmlNode *node = element->children; node; node = node->next) {
            if (node->type == XML_TEXT_NODE) {
                QString text = QString::fromUtf8(reinterpret_cast<const char *>(node->content));
                setText(node, text.replace(lineBreak, u" "_s));
            } else if (node->type == XML_ELEMENT_NODE) {
                joinLines(node);
            }
        }
    }

    static std::vector<Word> wordsOf(xmlNode *element)
    {
        std::vector<Word> words;
        bool isNew = true;
        const auto add = [&](xmlNode *node) {
            if (isNew) {
                words.emplace_back();
                isNew = false;
            }
            words.back().length += lengthOf(node);
            words.back().nodes.push_back(node);
        };
        while (xmlNode *node = element->children) {
            xmlUnlinkNode(node);
            if (node->type != XML_TEXT_NODE) {
                joinLines(node);
                add(node);
                continue;
            }
            const QString text = QString::fromUtf8(reinterpret_cast<const char *>(node->content));
            for (qsizetype start = 0; start < text.size();) {
                qsizetype end = start;
                while (end < text.size() && !isSpace(text[end])) {
                    ++end;
                }
                if (end > start) {
                    add(xmlNewDocText(element->doc, chars(text.sliced(start, end - start).toUtf8().constData())));
                }
                if (end < text.size()) {
                    isNew = true;
                }
                start = end + 1;
            }
            xmlFreeNode(node);
        }
        return words;
    }

    void wrap(xmlNode *element, int level) const
    {
        bool hasText = false;
        for (const xmlNode *node = element->children; node; node = node->next) {
            if (node->type != XML_TEXT_NODE && node->type != XML_ELEMENT_NODE) {
                return; // Leave CDATA and comments alone.
            }
            hasText = hasText || (node->type == XML_TEXT_NODE && !contentOf(node).isEmpty());
        }
        if (!hasText) {
            return;
        }
        const auto columns = [&](int depth) {
            constexpr int TabWidth = 4;
            return depth * (m_unit == "\t"_L1 ? TabWidth : m_unit.size());
        };
        const std::vector<Word> words = wordsOf(element);
        // "<p/>" becomes "<p>" and "</p>"; there is one space less than words.
        qsizetype length = columns(level) + lengthOf(element) - 1 + 3 + xmlStrlen(element->name) - 1;
        for (const Word &word : words) {
            length += word.length + 1;
        }
        const auto space = [&](const QString &text) {
            xmlAddChild(element, xmlNewDocText(element->doc, chars(text.toUtf8().constData())));
        };
        const bool fits = length <= m_width;
        const QString lineBreak = u'\n' + m_unit.repeated(level + 1);
        qsizetype column = m_width; // Begin with a line break.
        for (bool isFirst = true; const Word &word : words) {
            if (!fits && (isFirst || column + 1 + word.length > m_width)) {
                space(lineBreak);
                column = columns(level + 1) + word.length;
            } else if (!isFirst) {
                space(u" "_s);
                column += 1 + word.length;
            }
            isFirst = false;
            for (xmlNode *node : word.nodes) {
                xmlAddChild(element, node);
            }
        }
        if (!fits) {
            space(u'\n' + m_unit.repeated(level));
        }
    }

    const QString m_unit;
    const int m_width;
};

} // namespace

Result sort(const QString &text, const std::optional<QString> &indent, int width)
{
    QList<Diagnostic> warnings;
    const QString output = xml::format(text, indent, [&](xmlNode *root) {
        requireComponent(root);
        const QStringList changes = Modernizer(root).run();
        if (!changes.isEmpty()) {
            warnings.append({Severity::Warning, _("Outdated parts were replaced: {changes}").replace("{changes}"_L1, changes.join(", "_L1))});
        }
        convertDeveloperName(root, warnings);
        cleanReleases(root, warnings);
        checkLaunchables(root, warnings);
        checkRequired(root, warnings);
        if (width > 0 && indent) {
            Wrapper(*indent, width).wrapBelow(root);
        }
        return arrange(root);
    });
    return {output, warnings};
}

} // namespace caki::metainfo
