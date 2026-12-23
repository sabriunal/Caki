#include "brackets.h"

#include "tool.h"

void caki::checkBrackets(QStringView text, const QList<Bracket> &brackets)
{
    const auto fail = [&](const Bracket &bracket) {
        throw ToolError(_("Unmatched bracket: {bracket}").replace("{bracket}"_L1, bracket.character), text, bracket.offset);
    };
    const auto opening = [](QChar closing) {
        return closing == u')' ? u'(' : closing == u']' ? u'[' : closing == u'}' ? u'{' : u'\0';
    };

    QList<Bracket> opened;
    for (const Bracket &bracket : brackets) {
        const QChar partner = opening(bracket.character);
        if (partner.isNull()) {
            opened.append(bracket);
        } else if (!opened.isEmpty() && opened.last().character == partner) {
            opened.removeLast();
        } else {
            fail(bracket);
        }
    }
    if (!opened.isEmpty()) {
        fail(opened.last());
    }
}
