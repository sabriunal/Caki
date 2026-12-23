#include "textio.h"

#include <QRegularExpression>
#include <QStringConverter>

using namespace Qt::StringLiterals;

namespace {

/// The encoding in the XML declaration, or UTF-8 if there is none that is known
QByteArray declaredEncoding(const QString &start)
{
    static const QRegularExpression pattern(uR"(^<\?xml[^>]*?\sencoding\s*=\s*["']([A-Za-z0-9._-]+)["'])"_s);
    const QByteArray name = pattern.match(start).captured(1).toLatin1();
    return !name.isEmpty() && QStringDecoder(name).isValid() ? name : QByteArray("UTF-8");
}

std::optional<QString> decodeWith(QStringDecoder &&decoder, const QByteArray &data)
{
    const QString text = decoder(data);
    if (decoder.hasError() || !text.isValidUtf16()) {
        return std::nullopt;
    }
    return text;
}

} // namespace

std::optional<QString> caki::textio::decode(const QByteArray &data)
{
    if (const auto encoding = QStringConverter::encodingForData(data)) {
        return decodeWith(QStringDecoder(*encoding), data);
    }
    // The declaration is at the start, in ASCII.
    const QByteArray name = declaredEncoding(QString::fromLatin1(data.first(qMin(data.size(), 1000))));
    return decodeWith(QStringDecoder(name), data);
}

std::optional<QByteArray> caki::textio::encode(const QString &text)
{
    if (!text.isValidUtf16()) {
        return std::nullopt;
    }
    const QByteArray name = declaredEncoding(text.first(qMin(text.size(), 1000)));
    if (name.compare("UTF-8", Qt::CaseInsensitive) == 0) {
        return text.toUtf8();
    }
    // Without the byte order in its name, the encoding needs a BOM.
    const bool bom = name.compare("UTF-16", Qt::CaseInsensitive) == 0 || name.compare("UTF-32", Qt::CaseInsensitive) == 0;
    QStringEncoder encoder(name, bom ? QStringConverter::Flag::WriteBom : QStringConverter::Flag::Default);
    const QByteArray data = encoder(text);
    // Not every converter reports characters it had to replace.
    if (encoder.hasError() || QString(QStringDecoder(name)(data)) != text) {
        return std::nullopt;
    }
    return data;
}
