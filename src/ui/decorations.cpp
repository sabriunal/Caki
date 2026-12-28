#include "decorations.h"

#include <QAbstractTextDocumentLayout>
#include <QPainter>
#include <QTextDocument>

using namespace Qt::StringLiterals;

namespace caki {

LineDecorations::LineDecorations(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    connect(this, &LineDecorations::changed, this, [this] {
        update();
    });
}

QQuickTextDocument *LineDecorations::document() const
{
    return m_document;
}

void LineDecorations::setDocument(QQuickTextDocument *document)
{
    if (document == m_document) {
        return;
    }
    if (m_document) {
        m_document->textDocument()->disconnect(this);
        m_document->textDocument()->documentLayout()->disconnect(this);
    }
    m_document = document;
    if (document) {
        connect(document->textDocument(), &QTextDocument::contentsChanged, this, [this] {
            update();
        });
        connect(document->textDocument(), &QTextDocument::blockCountChanged, this, &LineDecorations::lineCountChanged);
        // Lines that wrap move those below when the width changes.
        connect(document->textDocument()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, [this] {
            update();
        });
    }
    Q_EMIT changed();
    Q_EMIT lineCountChanged();
}

QRectF LineDecorations::rect(const QTextBlock &block) const
{
    const QRectF rect = m_document->textDocument()->documentLayout()->blockBoundingRect(block);
    return QRectF(0, rect.top() + m_offset, width(), rect.height());
}

int LineDecorations::firstVisible() const
{
    const QTextDocument *document = m_document->textDocument();
    int low = 0;
    int high = document->blockCount() - 1;
    while (low < high) {
        const int middle = (low + high) / 2;
        if (rect(document->findBlockByNumber(middle)).bottom() < 0) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return low;
}

void LineDecorations::paint(QPainter *painter)
{
    if (!m_document) {
        return;
    }
    const QTextDocument *document = m_document->textDocument();
    for (const QVariant &item : std::as_const(m_marks)) {
        const QVariantMap mark = item.toMap();
        const QTextBlock block = document->findBlockByNumber(mark[u"line"_s].toInt() - 1);
        if (block.isValid()) {
            const QRectF area = rect(block);
            if (area.bottom() >= 0 && area.top() <= height()) {
                painter->fillRect(area, mark[u"color"_s].value<QColor>());
            }
        }
    }
    if (!m_numbers) {
        return;
    }
    painter->setFont(m_font);
    painter->setPen(m_color);
    for (QTextBlock block = document->findBlockByNumber(firstVisible()); block.isValid(); block = block.next()) {
        const QRectF area = rect(block);
        if (area.top() > height()) {
            break;
        }
        painter->drawText(area.adjusted(0, 0, -8, 0), Qt::AlignRight, QString::number(block.blockNumber() + 1));
    }
}

} // namespace caki
