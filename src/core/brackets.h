// Bracket matching shared by the JavaScript and CSS tools
#pragma once

#include <QList>
#include <QStringView>

namespace caki {

struct Bracket {
    QChar character;
    qsizetype offset;
};

/// Throws a ToolError at the first unmatched bracket.
void checkBrackets(QStringView text, const QList<Bracket> &brackets);

} // namespace caki
