#pragma once

#include <QColor>
#include <QFont>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QQuickTextDocument>
#include <QTextBlock>
#include <QTextDocument>
#include <QVariantList>

namespace caki {

/// Paints line numbers next to a QML TextArea if `numbers` is set, and tints
/// the marked lines behind it.
class LineDecorations : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *document READ document WRITE setDocument NOTIFY changed)
    /// Vertical position of the first line inside this item
    Q_PROPERTY(qreal offset MEMBER m_offset NOTIFY changed)
    Q_PROPERTY(bool numbers MEMBER m_numbers NOTIFY changed)
    Q_PROPERTY(QFont font MEMBER m_font NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
    /// Those of the text; TextEdit also counts the ones that only wrap.
    Q_PROPERTY(int lineCount READ lineCount NOTIFY lineCountChanged)
    /// List of {line, color} maps
    Q_PROPERTY(QVariantList marks MEMBER m_marks NOTIFY changed)

public:
    explicit LineDecorations(QQuickItem *parent = nullptr);

    QQuickTextDocument *document() const;
    void setDocument(QQuickTextDocument *document);
    int lineCount() const { return m_document ? m_document->textDocument()->blockCount() : 1; }

    void paint(QPainter *painter) override;

Q_SIGNALS:
    void changed();
    void lineCountChanged();

private:
    QRectF rect(const QTextBlock &block) const;
    int firstVisible() const;

    QPointer<QQuickTextDocument> m_document;
    qreal m_offset = 0;
    bool m_numbers = false;
    QFont m_font;
    QColor m_color;
    QVariantList m_marks;
};

} // namespace caki
