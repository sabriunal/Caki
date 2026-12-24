#include "nuget.h"

#include "json.h"

#include <QRegularExpression>
#include <QSet>

namespace caki::nuget {
namespace {

json::Value string(const QString &text)
{
    return {.type = json::Value::String, .text = text};
}

} // namespace

QList<Package> parse(const QString &text)
{
    static const QRegularExpression separator(uR"([\s,;"'\[\]]+)"_s);
    static const QRegularExpression name(uR"(^\w[\w.-]*$)"_s);
    static const QRegularExpression slash(u"[/@]"_s);
    QList<Package> packages;
    for (const QString &item : text.split(separator, Qt::SkipEmptyParts)) {
        const qsizetype end = item.indexOf(slash);
        const Package package{item.first(end < 0 ? item.size() : end), end < 0 ? QString() : item.sliced(end + 1)};
        if (!name.match(package.name).hasMatch() || (end >= 0 && !isVersion(package.version))) {
            throw ToolError(_("This is not the name of a package: {name}").replace("{name}"_L1, item));
        }
        packages.append(package);
    }
    return packages;
}

bool isVersion(const QString &text)
{
    static const QRegularExpression version(uR"(^\d+(\.\d+){1,3}(-[0-9A-Za-z.-]+)?$)"_s);
    return version.match(text).hasMatch();
}

QUrl server()
{
    return QUrl(u"https://api.nuget.org/v3-flatcontainer/"_s);
}

QUrl url(const QUrl &server, const Package &package)
{
    const QString name = package.name.toLower();
    const QString version = package.version.toLower();
    return server.resolved(QUrl(name + u'/' + version + u'/' + name + u'.' + version + ".nupkg"_L1));
}

QString manifest(const QList<Source> &sources)
{
    json::Value list{.type = json::Value::Array};
    QSet<QUrl> seen;
    for (const Source &source : sources) {
        if (seen.contains(source.url)) {
            continue;
        }
        seen.insert(source.url);
        json::Value object{.type = json::Value::Object};
        object.members = {
            {u"type"_s, string(u"file"_s)},
            {u"url"_s, string(source.url.toString(QUrl::FullyEncoded))},
            {u"sha512"_s, string(source.sha512)},
            {u"dest"_s, string(u"nuget-sources"_s)},
            {u"dest-filename"_s, string(source.package.name + u'.' + source.package.version + ".nupkg"_L1)},
        };
        list.items.push_back(object);
    }
    QString text = json::dump(list, {});
    if (!text.endsWith(u'\n')) {
        text += u'\n';
    }
    return text;
}

} // namespace caki::nuget
