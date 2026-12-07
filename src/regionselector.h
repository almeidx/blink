#pragma once

#include "frozenscreens.h"
#include "windowlist.h"

#include <QColor>
#include <QFuture>
#include <QImage>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QRectF>

#include <memory>
#include <optional>
#include <vector>

class QPainter;

namespace blink {

class SelectionWindow;

// ShareX-style region picker. Covers every screen with its frozen image, dimmed: drag to select an area, click
// to take the window (or desktop) under the pointer, Esc or right click to cancel. A magnifier shows the pixels
// around the pointer. Selections are exact to the device pixel. For screenshots, a toolbar (or keys) switches to
// drawing rectangles, arrows, freehand lines and numbered steps over the frozen screens, in a choice of colours;
// grab() bakes them into the picked area. Right click on a drawing removes it.
class RegionSelector final : public QObject {
    Q_OBJECT

public:
    enum class Purpose { Screenshot, Recording };
    enum class Tool { Select, Rectangle, Arrow, Freehand, Step }; // in toolbar order

    // `windows` to snap to may arrive after show().
    RegionSelector(std::vector<ScreenImage> screens, QFuture<QList<WindowList::Window>> windows, Purpose purpose, bool magnifier,
                   QObject *parent = nullptr);
    ~RegionSelector() override;

    void show();

    // The pixels of `region` (global logical coordinates), with the annotations drawn over it. Without any, a
    // read-only view into the frozen screen when one screen covers it; composed at the highest scale when it
    // spans screens.
    QImage grab(const QRectF &region) const;
    // The highest scale among the screens `region` covers.
    qreal scale(const QRectF &region) const;

Q_SIGNALS:
    // In global logical coordinates, on device pixel boundaries. `app` is the app of a window taken whole by a click
    // (or Enter); empty for dragged areas and the desktop.
    void selected(const QRectF &region, const QString &app);
    void cancelled();

private:
    friend class SelectionWindow;

    struct Screen {
        QRect geometry; // logical
        qreal scale = 1;
        QImage image;   // device pixels, device pixel ratio 1
        QImage dimmed;  // the backdrop
        std::unique_ptr<SelectionWindow> window;
    };
    struct Pixel {
        int screen = -1;
        QPoint position; // device pixels within the screen
    };
    struct Coverage {
        std::vector<int> screens; // that a region overlaps
        qreal scale = 0;          // the highest of theirs
    };
    struct Annotation {
        Tool tool = Tool::Rectangle; // never Select
        QColor color;
        QPointF from;                // global logical; the centre of a step
        QPointF to;                  // an arrow points here
        std::vector<QPointF> points; // of a freehand line
        int number = 0;              // of a step
        QRectF box;                  // what from, to and points span
    };

    int screenAt(const QPointF &global) const; // nearest screen when between or outside them
    Pixel pixelAt(const QPointF &global) const;
    QRectF pixelRect(const Pixel &pixel) const; // logical
    QRectF clipToScreens(const QRectF &region) const;
    Coverage coverage(const QRectF &region) const;
    QRect toDevice(int screen, const QRectF &region) const;
    QRectF selection() const; // the area that release (or click) would pick
    const WindowList::Window *selectedWindow() const; // the window selection() takes whole, if any
    QSize selectionSize(const QRectF &region) const;
    Annotation newAnnotation(const QPointF &at) const; // with the current tool and colour
    void updateDraft(const QPointF &global);
    static bool hits(const Annotation &annotation, const QPointF &global);
    bool removeAt(const QPointF &global); // the topmost annotation there; false when there is none
    QRect deviceBounds(int screen, const QRectF &box) const; // device pixels that painting an annotation spanning `box` may touch
    // `origin` is the global logical position of the painter's (0, 0); the painter works in device pixels. Only what
    // comes near `clip` (global logical) is drawn, so a long freehand line costs what its part in a small area does.
    static void paint(QPainter &painter, const Annotation &annotation, const QPointF &origin, qreal scale, const QRectF &clip);

    QPointF pointerMoved(int screen, const QPointF &local); // returns the global position
    void pressed(int screen, const QPointF &local, Qt::MouseButton button);
    void released(int screen, const QPointF &local, Qt::MouseButton button);
    void keyPressed(int key, Qt::KeyboardModifiers modifiers);
    void pointerLeft(int screen);
    void pointerOnToolbar(); // nothing is under the pointer to pick or draw on
    void setTool(Tool tool);
    void setColor(int index); // into kAnnotationColors
    void undo();
    bool close(); // hides the overlay; false when it already was
    void cancel();
    void finish(const QRectF &region, const WindowList::Window *window);
    void refresh();

    std::vector<Screen> screens_;
    QList<WindowList::Window> windows_;
    Purpose purpose_;
    bool magnifier_;
    Tool tool_ = Tool::Select;
    int color_ = 0;
    std::vector<Annotation> annotations_; // oldest first
    std::optional<Annotation> draft_;     // being drawn, while the button is down
    std::optional<QPointF> pointer_; // global logical, while over one of our windows
    int pointerScreen_ = -1;
    std::optional<Pixel> anchor_;    // where the button went down, to select or to draw
    QPointF pressPosition_;
    bool dragging_ = false;
    bool pressedOnce_ = false;       // hides the hint
    bool done_ = false;
};

} // namespace blink
