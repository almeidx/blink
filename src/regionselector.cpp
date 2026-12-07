#include "regionselector.h"

#include "colors.h"

#include <LayerShellQt/Window>

#include <QFontInfo>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPen>
#include <QRasterWindow>
#include <QScreen>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>

namespace blink {

using namespace Qt::StringLiterals;

namespace {

constexpr qreal kDragThreshold = 3;   // logical pixels the pointer moves before a press becomes a drag
constexpr int kMagnifierCells = 15;   // odd, so the middle cell is the pixel under the pointer
constexpr qreal kMagnifierCell = 8;   // logical size of one magnified pixel
constexpr qreal kMagnifierOffset = 24; // logical distance between the pointer and the magnifier
constexpr qreal kLabelPadding = 4;    // logical
constexpr qreal kHintMargin = 24;     // logical
constexpr qreal kStroke = 3;          // logical width of annotation lines
constexpr qreal kStepRadius = 12;     // logical
constexpr qreal kHitSlack = 4;        // logical distance from a drawing that still counts as on it
constexpr qreal kToolbarButton = 32;  // logical
// Toolbar buttons, left to right: the tools, undo, the colours.
constexpr int kToolCount = 5;
constexpr int kUndoButton = kToolCount;
constexpr int kFirstColorButton = kUndoButton + 1;
constexpr int kButtonCount = kFirstColorButton + static_cast<int>(kAnnotationColors.size());

QRect alignedDevice(const QRectF &device)
{
    const QPoint topLeft(static_cast<int>(std::lround(device.left())), static_cast<int>(std::lround(device.top())));
    const QPoint bottomRight(static_cast<int>(std::lround(device.right())), static_cast<int>(std::lround(device.bottom())));
    return QRect(topLeft, bottomRight - QPoint(1, 1));
}

qreal strokeWidth(qreal scale)
{
    return std::max(1.0, std::round(kStroke * scale));
}

void extend(QRectF &box, const QPointF &point)
{
    box.setCoords(std::min(box.left(), point.x()), std::min(box.top(), point.y()), std::max(box.right(), point.x()),
                  std::max(box.bottom(), point.y()));
}

qreal distanceToSegment(const QPointF &point, const QPointF &a, const QPointF &b)
{
    const QPointF ab = b - a;
    const qreal lengthSquared = QPointF::dotProduct(ab, ab);
    const qreal t = lengthSquared > 0 ? std::clamp(QPointF::dotProduct(point - a, ab) / lengthSquared, 0.0, 1.0) : 0;
    const QPointF apart = point - (a + ab * t);
    return std::hypot(apart.x(), apart.y());
}

// In device pixels. An arrow points at `to`; a rectangle sits on whole pixels so its edges stay sharp.
void paintShape(QPainter &painter, RegionSelector::Tool tool, const QPointF &from, const QPointF &to, qreal width, const QColor &color)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    if (tool == RegionSelector::Tool::Rectangle) {
        const qreal half = std::fmod(width, 2) == 1 ? 0.5 : 0;
        painter.setPen(QPen(color, width, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(QRectF(QPointF(std::round(from.x()) + half, std::round(from.y()) + half),
                                QPointF(std::round(to.x()) + half, std::round(to.y()) + half))
                             .normalized());
    } else if (const qreal length = std::hypot(to.x() - from.x(), to.y() - from.y()); length > 0) {
        const qreal head = std::min(length, 5 * width);
        const QPointF direction = (to - from) / length;
        const QPointF side = QPointF(-direction.y(), direction.x()) * (head / 2);
        const QPointF base = to - direction * head;
        painter.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(from, base);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        const QPointF tip[] = {to, base + side, base - side};
        painter.drawConvexPolygon(tip, 3);
    }
    painter.restore();
}

// In device pixels: a disc with its number in whichever of black and white shows on it.
void paintStep(QPainter &painter, const QPointF &centre, qreal radius, int number, const QColor &color)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(centre, radius, radius);
    QFont font = QGuiApplication::font();
    font.setBold(true);
    font.setPixelSize(std::max(1, static_cast<int>(std::lround(radius * 1.1))));
    painter.setFont(font);
    painter.setPen(qGray(color.rgb()) > 150 ? Qt::black : Qt::white);
    painter.drawText(QRectF(centre - QPointF(radius, radius), QSizeF(2 * radius, 2 * radius)), Qt::AlignCenter, QString::number(number));
    painter.restore();
}

} // namespace

// One overlay per screen: a layer-shell surface above everything, including panels. Paints in the frozen
// image's own pixels, so the image is copied 1:1 into the backing store and outlines are exact.
class SelectionWindow final : public QRasterWindow {
public:
    SelectionWindow(RegionSelector *selector, int index, QScreen *screen);

    void refresh();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool event(QEvent *event) override;

private:
    struct Decorations {
        QRect highlight; // bright, in the image's pixels
        QRect frame;     // highlight plus its border
        QRect label;
        QString labelText;
        QRect magnifier;     // the zoomed pixels and the caption under them
        QRect magnifierBox;  // the zoomed pixels
        QPoint magnified;    // the pixel under the pointer
        QString caption;     // its position and colour
        QRect hint;
        QRect draft;     // the annotation being drawn
        size_t draftSize = 0; // points in it, when it is a freehand line
        QRect draftTail; // the newest segment of that line
        QRect marks;     // every finished annotation
        size_t markCount = 0;
        RegionSelector::Tool tool = RegionSelector::Tool::Select;
        int color = 0;

        bool operator==(const Decorations &) const = default;
    };

    const RegionSelector::Screen &screen() const { return selector_->screens_[index_]; }
    Decorations compute() const;
    QRect labelRect(const QString &text, QPoint anchor, bool above) const;
    void paintArea(QPainter &painter, const QRect &area) const;
    void paintLabel(QPainter &painter, const QRect &rect, const QString &text) const;
    void paintMagnifier(QPainter &painter) const;
    void paintToolbar(QPainter &painter) const;
    QRect buttonRect(int button) const;
    bool hoverToolbar(const QPointF &position); // logical; true when the pointer is on the toolbar and not dragging
    QRect toDevice(const QRect &logical) const;
    QRect toLogical(const QRect &device) const;

    RegionSelector *selector_;
    int index_;
    qreal scale_;
    int border_;
    QFont font_;
    QColor accent_;
    QString hintText_;
    QRect toolbar_; // empty when recording
    bool onToolbar_ = false;
    Decorations current_;
};

SelectionWindow::SelectionWindow(RegionSelector *selector, int index, QScreen *screen)
    : selector_(selector)
    , index_(index)
    , scale_(selector->screens_[index].scale)
    , border_(std::max(1, static_cast<int>(std::lround(1.5 * scale_))))
    , font_(QGuiApplication::font())
{
    font_.setPixelSize(static_cast<int>(std::lround(QFontInfo(font_).pixelSize() * scale_)));
    const bool recording = selector->purpose_ == RegionSelector::Purpose::Recording;
    accent_ = recording ? kRecordingColor : QGuiApplication::palette().color(QPalette::Highlight);
    hintText_ = recording ? RegionSelector::tr("Drag to select the area to record  ·  Click to record a window  ·  Esc to cancel")
                          : RegionSelector::tr("Drag to select an area  ·  Click to capture a window  ·  Enter to capture the screen  ·  "
                                               "Right click a drawing to remove it  ·  Esc to cancel");
    if (!recording) {
        const int padding = static_cast<int>(std::lround(kLabelPadding * scale_));
        const int button = static_cast<int>(std::lround(kToolbarButton * scale_));
        const QSize size(kButtonCount * button + (kButtonCount + 1) * padding, button + 2 * padding);
        toolbar_ = QRect(
            QPoint((selector->screens_[index].image.width() - size.width()) / 2, static_cast<int>(std::lround(kHintMargin * scale_))),
            size);
    }

    setScreen(screen);
    setGeometry(screen->geometry());
    setCursor(Qt::CrossCursor);
    auto *layer = LayerShellQt::Window::get(this);
    layer->setScope(u"blink-region"_s);
    layer->setLayer(LayerShellQt::Window::LayerOverlay);
    // NOLINTBEGIN(bugprone-signed-bitwise): the anchors are an unscoped enum, ORed as intended.
    layer->setAnchors({LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom | LayerShellQt::Window::AnchorLeft
                       | LayerShellQt::Window::AnchorRight});
    // NOLINTEND(bugprone-signed-bitwise)
    layer->setExclusiveZone(-1);
    layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
    layer->setScreen(screen);
    current_ = compute();
}

QRect SelectionWindow::toDevice(const QRect &logical) const
{
    const int left = static_cast<int>(std::floor(logical.left() * scale_));
    const int top = static_cast<int>(std::floor(logical.top() * scale_));
    const int right = static_cast<int>(std::ceil((logical.right() + 1) * scale_));
    const int bottom = static_cast<int>(std::ceil((logical.bottom() + 1) * scale_));
    return QRect(left, top, right - left, bottom - top);
}

QRect SelectionWindow::toLogical(const QRect &device) const
{
    const int left = static_cast<int>(std::floor(device.left() / scale_));
    const int top = static_cast<int>(std::floor(device.top() / scale_));
    const int right = static_cast<int>(std::ceil((device.right() + 1) / scale_));
    const int bottom = static_cast<int>(std::ceil((device.bottom() + 1) / scale_));
    return QRect(left, top, right - left, bottom - top);
}

QRect SelectionWindow::labelRect(const QString &text, QPoint anchor, bool above) const
{
    const int padding = static_cast<int>(std::lround(kLabelPadding * scale_));
    const QSize size = QFontMetrics(font_).size(Qt::TextSingleLine, text) + QSize(2 * padding, padding);
    const QRect bounds = screen().image.rect();
    QRect rect(anchor, size);
    if (above)
        rect.moveBottom(anchor.y() - 1);
    if (rect.top() < bounds.top())
        rect.moveTop(anchor.y() + padding);
    rect.moveLeft(std::clamp(rect.left(), bounds.left(), std::max(bounds.left(), bounds.right() - size.width())));
    rect.moveTop(std::clamp(rect.top(), bounds.top(), std::max(bounds.top(), bounds.bottom() - size.height())));
    return rect;
}

SelectionWindow::Decorations SelectionWindow::compute() const
{
    Decorations d;
    const RegionSelector &s = *selector_;
    const QRect bounds = screen().image.rect();

    if (const QRectF region = s.selection(); !region.isEmpty()) {
        d.highlight = s.toDevice(index_, region) & bounds;
        if (!d.highlight.isEmpty())
            d.frame = d.highlight.adjusted(-border_, -border_, border_, border_);
        // The size goes on the screen that has the selection's top left corner.
        if (s.screenAt(region.topLeft() + QPointF(0.01, 0.01)) == index_) {
            const QSize size = s.selectionSize(region);
            d.labelText = QString::number(size.width()) + u" × "_s + QString::number(size.height());
            const QRect corner = s.toDevice(index_, region);
            d.label = labelRect(d.labelText, QPoint(corner.left(), corner.top() - border_), true);
        }
    }

    if (s.magnifier_ && s.pointer_ && s.pointerScreen_ == index_) {
        const QPointF local = (*s.pointer_ - QPointF(screen().geometry.topLeft())) * scale_;
        d.magnified = QPoint(std::clamp(static_cast<int>(std::floor(local.x())), 0, bounds.width() - 1),
                             std::clamp(static_cast<int>(std::floor(local.y())), 0, bounds.height() - 1));
        d.caption = QString::number(d.magnified.x()) + u", "_s + QString::number(d.magnified.y()) + u"   "_s
                  + screen().image.pixelColor(d.magnified).name(QColor::HexRgb).toUpper();

        const int side = kMagnifierCells * static_cast<int>(std::lround(kMagnifierCell * scale_));
        const int padding = static_cast<int>(std::lround(kLabelPadding * scale_));
        const QFontMetrics metrics(font_);
        const QSize caption(std::max(side, metrics.horizontalAdvance(d.caption) + 2 * padding), metrics.height() + padding);
        const QSize size(caption.width(), side + caption.height());
        const int offset = static_cast<int>(std::lround(kMagnifierOffset * scale_));
        QPoint topLeft = d.magnified + QPoint(offset, offset);
        if (topLeft.x() + size.width() > bounds.width())
            topLeft.setX(d.magnified.x() - offset - size.width());
        if (topLeft.y() + size.height() > bounds.height())
            topLeft.setY(d.magnified.y() - offset - size.height());
        d.magnifier = QRect(topLeft, size);
        d.magnifierBox = QRect(topLeft + QPoint((size.width() - side) / 2, 0), QSize(side, side));
    }

    if (s.draft_) {
        const RegionSelector::Annotation &draft = *s.draft_;
        d.draft = s.deviceBounds(index_, draft.box) & bounds;
        if (const size_t count = draft.points.size(); count > 1) {
            d.draftSize = count;
            d.draftTail = s.deviceBounds(index_, QRectF(draft.points[count - 2], draft.points[count - 1]).normalized()) & bounds;
        }
    }
    for (const RegionSelector::Annotation &annotation : s.annotations_)
        d.marks |= s.deviceBounds(index_, annotation.box) & bounds;
    d.markCount = s.annotations_.size();
    d.tool = s.tool_;
    d.color = s.color_;

    if (!s.pressedOnce_) {
        const int margin = static_cast<int>(std::lround(kHintMargin * scale_));
        d.hint = labelRect(hintText_, QPoint(0, toolbar_.isEmpty() ? margin : toolbar_.bottom() + 1 + margin / 2), false);
        d.hint.moveLeft((bounds.width() - d.hint.width()) / 2);
    }
    return d;
}

void SelectionWindow::refresh()
{
    const Decorations next = compute();
    if (next == current_)
        return;
    QRegion damage = QRegion(current_.highlight).xored(QRegion(next.highlight));
    if (current_.frame != next.frame)
        damage += QRegion(current_.frame).subtracted(QRegion(current_.highlight)) + QRegion(next.frame).subtracted(QRegion(next.highlight));
    if (current_.label != next.label || current_.labelText != next.labelText)
        damage += QRegion(current_.label) + QRegion(next.label);
    if (current_.magnifier != next.magnifier || current_.magnified != next.magnified || current_.caption != next.caption)
        damage += QRegion(current_.magnifier) + QRegion(next.magnifier);
    if (current_.hint != next.hint)
        damage += QRegion(current_.hint) + QRegion(next.hint);
    if (current_.draft != next.draft || current_.draftSize != next.draftSize) {
        // A freehand line that grew needs only its new end painted.
        if (current_.draftSize > 0 && next.draftSize > current_.draftSize)
            damage += next.draftTail;
        else
            damage += QRegion(current_.draft) + QRegion(next.draft);
    }
    // The count too: removing an annotation inside the others' bounds leaves `marks` as it was.
    if (current_.marks != next.marks || current_.markCount != next.markCount)
        damage += QRegion(current_.marks) + QRegion(next.marks);
    // The undo button is dimmed while there is nothing to undo.
    if (current_.tool != next.tool || current_.color != next.color || (current_.markCount == 0) != (next.markCount == 0))
        damage += toolbar_;
    current_ = next;

    QRegion logical;
    for (const QRect &rect : damage)
        logical += toLogical(rect);
    update(logical);
}

void SelectionWindow::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    // Work in the frozen image's pixels: with the device pixel ratio cancelled out, blits are plain copies.
    painter.setWorldTransform(QTransform::fromScale(1 / scale_, 1 / scale_));
    const QRect bounds = screen().image.rect();
    for (const QRect &rect : event->region()) {
        if (const QRect area = toDevice(rect) & bounds; !area.isEmpty())
            paintArea(painter, area);
    }
}

void SelectionWindow::paintArea(QPainter &painter, const QRect &area) const
{
    const RegionSelector::Screen &s = screen();
    painter.setClipRect(area);
    painter.drawImage(area.topLeft(), s.dimmed, area);
    if (const QRect bright = area & current_.highlight; !bright.isEmpty())
        painter.drawImage(bright.topLeft(), s.image, bright);
    if (area.intersects(current_.marks) || area.intersects(current_.draft)) {
        const QPointF origin(s.geometry.topLeft());
        const QRectF clip(origin + QPointF(area.topLeft()) / scale_, QSizeF(area.size()) / scale_);
        for (const RegionSelector::Annotation &annotation : selector_->annotations_)
            RegionSelector::paint(painter, annotation, origin, scale_, clip);
        if (selector_->draft_)
            RegionSelector::paint(painter, *selector_->draft_, origin, scale_, clip);
    }

    if (!current_.frame.isEmpty() && area.intersects(current_.frame)) {
        const QRect &f = current_.frame;
        const QRect &h = current_.highlight;
        painter.fillRect(QRect(f.left(), f.top(), f.width(), h.top() - f.top()), accent_);
        painter.fillRect(QRect(f.left(), h.bottom() + 1, f.width(), f.bottom() - h.bottom()), accent_);
        painter.fillRect(QRect(f.left(), h.top(), h.left() - f.left(), h.height()), accent_);
        painter.fillRect(QRect(h.right() + 1, h.top(), f.right() - h.right(), h.height()), accent_);
    }
    if (area.intersects(current_.label))
        paintLabel(painter, current_.label, current_.labelText);
    if (area.intersects(current_.hint))
        paintLabel(painter, current_.hint, hintText_);
    if (area.intersects(toolbar_))
        paintToolbar(painter);
    if (area.intersects(current_.magnifier))
        paintMagnifier(painter);
}

void SelectionWindow::paintLabel(QPainter &painter, const QRect &rect, const QString &text) const
{
    painter.fillRect(rect, QColor(0, 0, 0, 190));
    painter.setPen(Qt::white);
    painter.setFont(font_);
    painter.drawText(rect, Qt::AlignCenter, text);
}

void SelectionWindow::paintMagnifier(QPainter &painter) const
{
    const QImage &image = screen().image;
    const int cell = static_cast<int>(std::lround(kMagnifierCell * scale_));
    const QRect &box = current_.magnifierBox;
    const int half = kMagnifierCells / 2;

    painter.fillRect(box, Qt::black);
    const QRect source(current_.magnified - QPoint(half, half), QSize(kMagnifierCells, kMagnifierCells));
    if (const QRect visible = source & image.rect(); !visible.isEmpty()) {
        const QRect target(box.topLeft() + (visible.topLeft() - source.topLeft()) * cell, visible.size() * cell);
        painter.drawImage(target, image, visible); // nearest neighbour: no SmoothPixmapTransform
    }

    painter.setPen(QColor(0, 0, 0, 50));
    for (int i = 1; i < kMagnifierCells; ++i) {
        painter.drawLine(box.left() + i * cell, box.top(), box.left() + i * cell, box.bottom());
        painter.drawLine(box.left(), box.top() + i * cell, box.right(), box.top() + i * cell);
    }
    const QRect middle(box.topLeft() + QPoint(half * cell, half * cell), QSize(cell, cell));
    painter.setPen(Qt::black);
    painter.drawRect(middle.adjusted(-1, -1, 0, 0));
    painter.setPen(Qt::white);
    painter.drawRect(middle.adjusted(0, 0, -1, -1));
    painter.drawRect(box.adjusted(0, 0, -1, -1));

    const QRect caption(current_.magnifier.left(), box.bottom() + 1, current_.magnifier.width(),
                        current_.magnifier.bottom() - box.bottom());
    paintLabel(painter, caption, current_.caption);
}

QRect SelectionWindow::buttonRect(int button) const
{
    const int padding = static_cast<int>(std::lround(kLabelPadding * scale_));
    const int side = toolbar_.height() - 2 * padding;
    return QRect(toolbar_.left() + padding + button * (side + padding), toolbar_.top() + padding, side, side);
}

void SelectionWindow::paintToolbar(QPainter &painter) const
{
    using Tool = RegionSelector::Tool;
    painter.fillRect(toolbar_, QColor(0, 0, 0, 190));
    for (int i = 0; i < kButtonCount; ++i) {
        const QRect button = buttonRect(i);
        const int inset = button.width() / 4;
        const QRectF glyph = button.adjusted(inset, inset, -inset, -inset);
        if (i >= kFirstColorButton) {
            const int color = i - kFirstColorButton;
            if (color == current_.color)
                painter.fillRect(button, accent_);
            const QRect swatch = button.adjusted(inset / 2, inset / 2, -inset / 2, -inset / 2);
            painter.fillRect(swatch, QColor::fromRgb(kAnnotationColors[static_cast<size_t>(color)]));
            painter.setPen(QColor(255, 255, 255, 110)); // the dark ones still show on the toolbar
            painter.drawRect(swatch.adjusted(0, 0, -1, -1));
        } else if (i == kUndoButton) {
            // Most of a circle, ending in an arrow head that points back along it.
            const QColor ink = current_.markCount > 0 ? QColor(Qt::white) : QColor(255, 255, 255, 90);
            const auto onCircle = [&glyph](qreal degrees) {
                const qreal radians = qDegreesToRadians(degrees);
                return glyph.center() + QPointF(std::cos(radians), -std::sin(radians)) * (glyph.width() / 2);
            };
            painter.save();
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(QPen(ink, border_, Qt::SolidLine, Qt::RoundCap));
            painter.drawArc(glyph, 190 * 16, -210 * 16);
            painter.restore();
            paintShape(painter, Tool::Arrow, onCircle(150), onCircle(215), border_, ink);
        } else {
            const auto tool = static_cast<Tool>(i);
            if (tool == current_.tool)
                painter.fillRect(button, accent_);
            if (tool == Tool::Select) {
                painter.setPen(QPen(Qt::white, border_, Qt::DashLine));
                painter.drawRect(glyph.toRect().adjusted(0, 0, -1, -1));
            } else if (tool == Tool::Rectangle) {
                paintShape(painter, tool, glyph.topLeft(), glyph.bottomRight(), border_, Qt::white);
            } else if (tool == Tool::Arrow) {
                paintShape(painter, tool, glyph.bottomLeft(), glyph.topRight(), border_, Qt::white);
            } else if (tool == Tool::Freehand) {
                QPainterPath squiggle(QPointF(glyph.left(), glyph.bottom() - glyph.height() * 0.2));
                squiggle.cubicTo(QPointF(glyph.left() + glyph.width() * 0.35, glyph.top() - glyph.height() * 0.4),
                                 QPointF(glyph.left() + glyph.width() * 0.65, glyph.bottom() + glyph.height() * 0.4),
                                 QPointF(glyph.right(), glyph.top() + glyph.height() * 0.2));
                painter.save();
                painter.setRenderHint(QPainter::Antialiasing);
                painter.setPen(QPen(Qt::white, border_, Qt::SolidLine, Qt::RoundCap));
                painter.drawPath(squiggle);
                painter.restore();
            } else {
                paintStep(painter, glyph.center(), glyph.width() / 2, 1, Qt::white);
            }
        }
    }
}

bool SelectionWindow::hoverToolbar(const QPointF &position)
{
    // A drag that crosses the toolbar carries on underneath it.
    const bool over = !selector_->anchor_ && toolbar_.contains((position * scale_).toPoint());
    if (over != onToolbar_) {
        onToolbar_ = over;
        setCursor(over ? Qt::ArrowCursor : Qt::CrossCursor);
    }
    if (over)
        selector_->pointerOnToolbar();
    return over;
}

void SelectionWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (!hoverToolbar(event->position()))
        selector_->pointerMoved(index_, event->position());
}

void SelectionWindow::mousePressEvent(QMouseEvent *event)
{
    if (!hoverToolbar(event->position())) {
        selector_->pressed(index_, event->position(), event->button());
        return;
    }
    if (event->button() != Qt::LeftButton)
        return;
    const QPoint point = (event->position() * scale_).toPoint();
    for (int i = 0; i < kButtonCount; ++i) {
        if (!buttonRect(i).contains(point))
            continue;
        if (i >= kFirstColorButton)
            selector_->setColor(i - kFirstColorButton);
        else if (i == kUndoButton)
            selector_->undo();
        else
            selector_->setTool(static_cast<RegionSelector::Tool>(i));
    }
}

void SelectionWindow::mouseReleaseEvent(QMouseEvent *event)
{
    selector_->released(index_, event->position(), event->button());
}

void SelectionWindow::keyPressEvent(QKeyEvent *event)
{
    selector_->keyPressed(event->key(), event->modifiers());
}

bool SelectionWindow::event(QEvent *event)
{
    if (event->type() == QEvent::Enter) {
        if (const QPointF position = static_cast<QEnterEvent *>(event)->position(); !hoverToolbar(position))
            selector_->pointerMoved(index_, position);
    } else if (event->type() == QEvent::Leave) {
        selector_->pointerLeft(index_);
    }
    return QRasterWindow::event(event);
}

RegionSelector::RegionSelector(std::vector<ScreenImage> screens, QFuture<QList<WindowList::Window>> windows, Purpose purpose,
                               bool magnifier, QObject *parent)
    : QObject(parent), purpose_(purpose), magnifier_(magnifier)
{
    screens_.reserve(screens.size());
    for (ScreenImage &shot : screens) {
        Screen screen;
        screen.geometry = shot.screen->geometry();
        screen.scale = shot.image.devicePixelRatio();
        screen.image = std::move(shot.image);
        screen.image.setDevicePixelRatio(1);
        screen.dimmed = std::move(shot.dimmed);
        screens_.push_back(std::move(screen));
    }
    for (size_t i = 0; i < screens_.size(); ++i)
        screens_[i].window = std::make_unique<SelectionWindow>(this, static_cast<int>(i), screens[i].screen);

    // A frozen screen that went away cannot be selected from any more.
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &RegionSelector::cancel);
    windows.then(this, [this](const QList<WindowList::Window> &found) {
        windows_ = found;
        refresh();
    });
}

RegionSelector::~RegionSelector() = default;

void RegionSelector::show()
{
    for (Screen &screen : screens_)
        screen.window->show();
}

int RegionSelector::screenAt(const QPointF &global) const
{
    int nearest = 0;
    qreal nearestDistance = std::numeric_limits<qreal>::max();
    for (size_t i = 0; i < screens_.size(); ++i) {
        const QRectF g = screens_[i].geometry;
        if (g.contains(global))
            return static_cast<int>(i);
        const qreal dx = std::max({g.left() - global.x(), 0.0, global.x() - g.right()});
        const qreal dy = std::max({g.top() - global.y(), 0.0, global.y() - g.bottom()});
        if (const qreal distance = dx * dx + dy * dy; distance < nearestDistance) {
            nearestDistance = distance;
            nearest = static_cast<int>(i);
        }
    }
    return nearest;
}

RegionSelector::Pixel RegionSelector::pixelAt(const QPointF &global) const
{
    const int index = screenAt(global);
    const Screen &screen = screens_[index];
    const QPointF local = (global - QPointF(screen.geometry.topLeft())) * screen.scale;
    return {index, QPoint(std::clamp(static_cast<int>(std::floor(local.x())), 0, screen.image.width() - 1),
                          std::clamp(static_cast<int>(std::floor(local.y())), 0, screen.image.height() - 1))};
}

QRectF RegionSelector::pixelRect(const Pixel &pixel) const
{
    const Screen &screen = screens_[pixel.screen];
    return QRectF(QPointF(screen.geometry.topLeft()) + QPointF(pixel.position) / screen.scale, QSizeF(1, 1) / screen.scale);
}

QRectF RegionSelector::clipToScreens(const QRectF &region) const
{
    QRectF all;
    for (const Screen &screen : screens_)
        all |= QRectF(screen.geometry);
    return region & all;
}

QRect RegionSelector::toDevice(int index, const QRectF &region) const
{
    const Screen &screen = screens_[index];
    return alignedDevice(QRectF((region.topLeft() - QPointF(screen.geometry.topLeft())) * screen.scale, region.size() * screen.scale));
}

RegionSelector::Annotation RegionSelector::newAnnotation(const QPointF &at) const
{
    return {.tool = tool_,
            .color = QColor::fromRgb(kAnnotationColors[static_cast<size_t>(color_)]),
            .from = at,
            .to = at,
            .points = {},
            .number = 0,
            .box = QRectF(at, at)};
}

void RegionSelector::updateDraft(const QPointF &global)
{
    if (!draft_) {
        if (!dragging_)
            return;
        draft_ = newAnnotation(pressPosition_);
        if (tool_ == Tool::Freehand)
            draft_->points.push_back(pressPosition_);
    }
    Annotation &draft = *draft_;
    draft.to = global;
    if (draft.tool == Tool::Step) {
        draft.from = global;
        draft.box = QRectF(global, global);
    } else if (draft.tool == Tool::Freehand) {
        if (draft.points.back() != global) {
            draft.points.push_back(global);
            extend(draft.box, global);
        }
    } else {
        draft.box = QRectF(draft.from, global).normalized();
    }
}

bool RegionSelector::hits(const Annotation &annotation, const QPointF &global)
{
    const qreal slack = kStroke / 2 + kHitSlack;
    if (annotation.tool == Tool::Step)
        return distanceToSegment(global, annotation.from, annotation.from) <= kStepRadius + kHitSlack;
    if (!annotation.box.adjusted(-slack, -slack, slack, slack).contains(global))
        return false;
    if (annotation.tool == Tool::Rectangle) {
        // On its outline: the inside belongs to whatever is under it.
        const QRectF inside = annotation.box.adjusted(slack, slack, -slack, -slack);
        return !inside.isValid() || !inside.contains(global);
    }
    if (annotation.tool == Tool::Arrow)
        return distanceToSegment(global, annotation.from, annotation.to) <= slack;
    for (size_t i = 1; i < annotation.points.size(); ++i) {
        if (distanceToSegment(global, annotation.points[i - 1], annotation.points[i]) <= slack)
            return true;
    }
    return false;
}

bool RegionSelector::removeAt(const QPointF &global)
{
    for (auto it = annotations_.rbegin(); it != annotations_.rend(); ++it) {
        if (hits(*it, global)) {
            annotations_.erase(std::next(it).base());
            refresh();
            return true;
        }
    }
    return false;
}

QRect RegionSelector::deviceBounds(int index, const QRectF &box) const
{
    const Screen &screen = screens_[index];
    const QPointF origin(screen.geometry.topLeft());
    const qreal margin = (kStepRadius + 2) * screen.scale + 2; // a step's disc, wider than half an arrow head; antialiasing
    return QRectF((box.topLeft() - origin) * screen.scale, box.size() * screen.scale)
        .adjusted(-margin, -margin, margin, margin)
        .toAlignedRect();
}

void RegionSelector::paint(QPainter &painter, const Annotation &annotation, const QPointF &origin, qreal scale, const QRectF &clip)
{
    const qreal reach = kStepRadius + 2 + 2 / scale; // as deviceBounds() pads, in logical pixels
    const QRectF near = clip.adjusted(-reach, -reach, reach, reach);
    const QRectF &box = annotation.box;
    if (box.right() < near.left() || box.left() > near.right() || box.bottom() < near.top() || box.top() > near.bottom())
        return;
    const QPointF from = (annotation.from - origin) * scale;
    if (annotation.tool == Tool::Step) {
        paintStep(painter, from, kStepRadius * scale, annotation.number, annotation.color);
    } else if (annotation.tool == Tool::Freehand) {
        // The points stay as they are: the painter takes them from global logical to device pixels.
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(scale, scale);
        painter.translate(-origin);
        painter.setPen(QPen(annotation.color, strokeWidth(scale) / scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        // Runs of segments that come near the clip, each drawn as one short line: testing a segment is four
        // comparisons, and Qt rasterises one long tangled line far slower than the same line in pieces. Round caps
        // make the pieces meet exactly as round joins would.
        constexpr size_t kRunLength = 32; // segments
        const std::vector<QPointF> &points = annotation.points;
        const size_t none = points.size();
        size_t start = none; // of the run being collected
        for (size_t i = 1; i < points.size(); ++i) {
            const QPointF &a = points[i - 1];
            const QPointF &b = points[i];
            const bool visible = std::max(a.x(), b.x()) >= near.left() && std::min(a.x(), b.x()) <= near.right()
                              && std::max(a.y(), b.y()) >= near.top() && std::min(a.y(), b.y()) <= near.bottom();
            if (visible && start == none)
                start = i - 1;
            if (start != none && (!visible || i - start == kRunLength || i + 1 == points.size())) {
                const size_t end = visible ? i : i - 1; // the run's last point
                if (end > start)
                    painter.drawPolyline(points.data() + start, static_cast<int>(end - start + 1));
                start = visible ? i : none; // the next piece starts where this one ended
            }
        }
        painter.restore();
    } else {
        paintShape(painter, annotation.tool, from, (annotation.to - origin) * scale, strokeWidth(scale), annotation.color);
    }
}

QRectF RegionSelector::selection() const
{
    if (!pointer_ || tool_ != Tool::Select)
        return {};
    if (anchor_ && dragging_)
        return pixelRect(*anchor_) | pixelRect(pixelAt(*pointer_));
    if (const WindowList::Window *window = selectedWindow())
        return clipToScreens(window->frame);
    return screens_[screenAt(*pointer_)].geometry;
}

const WindowList::Window *RegionSelector::selectedWindow() const
{
    if (!pointer_ || tool_ != Tool::Select || (anchor_ && dragging_))
        return nullptr;
    for (const WindowList::Window &window : windows_) {
        if (window.frame.contains(*pointer_))
            return &window;
    }
    return nullptr;
}

RegionSelector::Coverage RegionSelector::coverage(const QRectF &region) const
{
    Coverage coverage;
    for (size_t i = 0; i < screens_.size(); ++i) {
        if (!(region & QRectF(screens_[i].geometry)).isEmpty()) {
            coverage.screens.push_back(static_cast<int>(i));
            coverage.scale = std::max(coverage.scale, screens_[i].scale);
        }
    }
    return coverage;
}

qreal RegionSelector::scale(const QRectF &region) const
{
    return coverage(region).scale;
}

QSize RegionSelector::selectionSize(const QRectF &region) const
{
    const Coverage covered = coverage(region);
    if (covered.screens.size() == 1)
        return toDevice(covered.screens.front(), region).size();
    return alignedDevice(QRectF(QPointF(), region.size() * covered.scale)).size();
}

QImage RegionSelector::grab(const QRectF &region) const
{
    const auto [covered, scale] = coverage(region);
    if (covered.empty())
        return {};
    if (covered.size() == 1) {
        const Screen &screen = screens_[covered.front()];
        const QRect rect = toDevice(covered.front(), region) & screen.image.rect();
        if (annotations_.empty()) {
            // A view of the frozen pixels rather than a copy: a desktop click grabs the whole 33 MB of a 4K screen,
            // and the PNG encoder reads it on the pool after this selector is deleted, so a handle to the frozen
            // image keeps the pixels alive as long as the view. Rows start at x * 4 because ScreenImage images are
            // 32-bit. The non-const constructor: setDevicePixelRatio() detaches, and Qt copies read-only data on
            // detach. Nothing writes through the result (encodePng and scaled() take it const).
            auto *holder = new QImage(screen.image);
            auto *bits = const_cast<uchar *>(screen.image.constScanLine(rect.y()) + static_cast<qsizetype>(rect.x()) * 4);
            QImage view(
                bits, rect.width(), rect.height(), screen.image.bytesPerLine(), screen.image.format(),
                [](void *info) { delete static_cast<QImage *>(info); }, holder);
            view.setDevicePixelRatio(screen.scale);
            return view;
        }
        QImage image = screen.image.copy(rect);
        QPainter painter(&image);
        const QPointF origin = QPointF(screen.geometry.topLeft()) + QPointF(rect.topLeft()) / screen.scale;
        for (const Annotation &annotation : annotations_)
            paint(painter, annotation, origin, screen.scale, region);
        painter.end();
        image.setDevicePixelRatio(screen.scale);
        return image;
    }

    // Spanning screens: compose at the highest scale; areas no screen covers stay transparent.
    QImage image(alignedDevice(QRectF(QPointF(), region.size() * scale)).size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for (const int index : covered) {
        const Screen &screen = screens_[index];
        const QRectF part = region & QRectF(screen.geometry);
        const QRect source = toDevice(index, part) & screen.image.rect();
        const QRect target = alignedDevice(QRectF((part.topLeft() - region.topLeft()) * scale, part.size() * scale));
        painter.drawImage(target, screen.image, source);
    }
    for (const Annotation &annotation : annotations_)
        paint(painter, annotation, region.topLeft(), scale, region);
    painter.end();
    image.setDevicePixelRatio(scale);
    return image;
}

void RegionSelector::refresh()
{
    for (Screen &screen : screens_)
        screen.window->refresh();
}

QPointF RegionSelector::pointerMoved(int screen, const QPointF &local)
{
    const QPointF global = QPointF(screens_[screen].geometry.topLeft()) + local;
    pointer_ = global;
    // While a button is down, Wayland keeps sending motion to the window it went down on, in its coordinates.
    pointerScreen_ = screenAt(global);
    if (anchor_ && !dragging_) {
        const QPointF moved = global - pressPosition_;
        dragging_ = std::abs(moved.x()) > kDragThreshold || std::abs(moved.y()) > kDragThreshold;
    }
    if (anchor_ && tool_ != Tool::Select)
        updateDraft(global);
    refresh();
    return global;
}

void RegionSelector::pressed(int screen, const QPointF &local, Qt::MouseButton button)
{
    const QPointF global = pointerMoved(screen, local);
    if (button == Qt::RightButton) {
        if (!anchor_) {
            if (!removeAt(global))
                cancel();
            return;
        }
        anchor_.reset();
        draft_.reset();
        dragging_ = false;
        refresh();
        return;
    }
    if (button != Qt::LeftButton)
        return;
    anchor_ = pixelAt(global);
    pressPosition_ = global;
    dragging_ = false;
    pressedOnce_ = true;
    if (tool_ == Tool::Step) {
        // Placed by the press; it follows the pointer until the button is let go.
        draft_ = newAnnotation(global);
        draft_->number = 1;
        for (const Annotation &annotation : annotations_)
            draft_->number = std::max(draft_->number, annotation.number + 1);
    }
    refresh();
}

void RegionSelector::released(int screen, const QPointF &local, Qt::MouseButton button)
{
    if (button != Qt::LeftButton || !anchor_)
        return;
    pointerMoved(screen, local);
    if (tool_ != Tool::Select) {
        if (draft_) {
            annotations_.push_back(std::move(*draft_));
            draft_.reset();
        }
        anchor_.reset();
        dragging_ = false;
        refresh();
        return;
    }
    const QRectF region = selection();
    const WindowList::Window *window = selectedWindow();
    anchor_.reset();
    dragging_ = false;
    if (!region.isEmpty())
        finish(region, window);
}

void RegionSelector::keyPressed(int key, Qt::KeyboardModifiers modifiers)
{
    if (key == Qt::Key_Escape) {
        cancel();
    } else if ((key == Qt::Key_Return || key == Qt::Key_Enter) && !anchor_ && pointer_) {
        // A drawing tool highlights nothing to take: Enter then captures the screen under the pointer.
        const QRectF region = tool_ == Tool::Select ? selection() : QRectF(screens_[screenAt(*pointer_)].geometry);
        if (!region.isEmpty())
            finish(region, selectedWindow());
    } else if (key == Qt::Key_Z && modifiers.testFlag(Qt::ControlModifier)) {
        undo();
    } else if (key == Qt::Key_S) {
        setTool(Tool::Select);
    } else if (key == Qt::Key_R) {
        setTool(Tool::Rectangle);
    } else if (key == Qt::Key_A) {
        setTool(Tool::Arrow);
    } else if (key == Qt::Key_F) {
        setTool(Tool::Freehand);
    } else if (key == Qt::Key_N) {
        setTool(Tool::Step);
    } else if (key >= Qt::Key_1 && key < Qt::Key_1 + static_cast<int>(kAnnotationColors.size())) {
        setColor(key - Qt::Key_1);
    }
}

void RegionSelector::pointerOnToolbar()
{
    if (!pointer_ && pointerScreen_ == -1)
        return;
    pointer_.reset();
    pointerScreen_ = -1;
    refresh();
}

void RegionSelector::setTool(Tool tool)
{
    // Recordings are not drawn on, and a drag keeps the tool it started with.
    if (purpose_ == Purpose::Recording || anchor_ || tool == tool_)
        return;
    tool_ = tool;
    refresh();
}

void RegionSelector::setColor(int index)
{
    if (purpose_ == Purpose::Recording || index == color_)
        return;
    color_ = index;
    refresh();
}

void RegionSelector::undo()
{
    if (anchor_ || annotations_.empty())
        return;
    annotations_.pop_back();
    refresh();
}

void RegionSelector::pointerLeft(int screen)
{
    // Moving onto another screen's overlay: its enter event takes over the pointer.
    if (pointerScreen_ == screen && !anchor_) {
        pointerScreen_ = -1;
        refresh();
    }
}

bool RegionSelector::close()
{
    if (done_)
        return false;
    done_ = true;
    for (Screen &screen : screens_)
        screen.window->hide();
    return true;
}

void RegionSelector::cancel()
{
    if (close())
        Q_EMIT cancelled();
}

void RegionSelector::finish(const QRectF &region, const WindowList::Window *window)
{
    const QString app = window ? window->app : QString();
    if (close())
        Q_EMIT selected(region, app);
}

} // namespace blink
