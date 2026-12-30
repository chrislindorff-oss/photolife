#include "ui/ViewerParts.h"

#include "thumb/ThumbnailCache.h"
#include "ui/ThemeManager.h"

#include <QFileInfo>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QMouseEvent>
#include <QPainterPath>
#include <QPainter>
#include <QScrollBar>
#include <QToolButton>

#include <algorithm>

namespace pl {

namespace {
constexpr int kStripPx = 64;
}

QToolButton *viewerButton(icons::Id id, const QString &text, const QString &tooltip, QWidget *parent,
                          bool iconOnly)
{
    auto *b = new QToolButton(parent);
    b->setProperty("viewerButton", true);   // views.qss
    b->setIcon(icons::icon(id, icons::Ink::Viewer));
    b->setIconSize(QSize(18, 18));
    b->setText(text);
    b->setToolTip(tooltip);
    b->setToolButtonStyle(iconOnly ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    b->setAutoRaise(true);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}

void makeViewerWindow(QWidget *viewer)
{
    viewer->setWindowFlags((viewer->windowFlags() & ~Qt::WindowType_Mask) | Qt::Window | Qt::WindowTitleHint
                           | Qt::WindowSystemMenuHint | Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint);
}

void toggleViewerFullScreen(QWidget *window, QRect &windowed)
{
    if (!window->isFullScreen()) {
        windowed = window->geometry();
        window->showFullScreen();
        // Qt counts it full screen at once; the window manager may not have
        // done it (geometry comes back from it). If it hasn't, show the
        // window again already full screen.
        const QPointer<QWidget> w(window);
        QTimer::singleShot(500, window, [w] {
            if (!w || !w->isVisible() || !w->isFullScreen() || !w->screen())
                return;
            const QRect screen = w->screen()->geometry();
            if (w->geometry().width() >= screen.width() && w->geometry().height() >= screen.height())
                return;   // it's done
            w->hide();
            w->showFullScreen();
        });
        return;
    }
    window->showNormal();
    const QPointer<QWidget> w(window);
    const QRect wanted = windowed;
    const auto putBack = [w, wanted] {
        if (!w || w->isFullScreen() || !w->screen())
            return;
        const QRect screen = w->screen()->availableGeometry();
        QRect r = wanted;
        if (!r.isValid() || r.width() >= screen.width() || r.height() >= screen.height()) {
            r = QRect(QPoint(), screen.size() * 0.8);
            r.moveCenter(screen.center());
        }
        if (w->geometry() != r)
            w->setGeometry(r);
    };
    // Once Qt has left full screen, and again once the window manager has.
    QTimer::singleShot(0, window, putBack);
    QTimer::singleShot(200, window, putBack);
}

// ---------------------------------------------------------------- filmstrip

ViewerFilmstrip::ViewerFilmstrip(QWidget *parent)
    : QListWidget(parent)
{
    setObjectName(QStringLiteral("viewerFilmstrip"));   // views.qss
    setViewMode(QListView::IconMode);
    setFlow(QListView::LeftToRight);
    setWrapping(false);
    setMovement(QListView::Static);
    setResizeMode(QListView::Fixed);
    setUniformItemSizes(true);
    setIconSize(QSize(kStripPx, kStripPx));
    setGridSize(QSize(kStripPx + 10, kStripPx + 10));
    setSpacing(0);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    setFocusPolicy(Qt::NoFocus);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setFixedHeight(kStripPx + 10 + 14);   // room for the scroll bar
    setFrameShape(QFrame::NoFrame);
    connect(this, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) { emit picked(row(item)); });
    connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, &ViewerFilmstrip::loadVisible);
}

void ViewerFilmstrip::setThumbnails(thumb::ThumbnailCache *thumbnails)
{
    if (m_thumbnails == thumbnails)
        return;
    if (m_thumbnails)
        disconnect(m_thumbnails, nullptr, this, nullptr);
    m_thumbnails = thumbnails;
    if (!m_thumbnails)
        return;
    connect(m_thumbnails, &thumb::ThumbnailCache::ready, this, [this](const QString &key, int px) {
        if (px != thumb::ThumbnailCache::kGridPx)
            return;
        for (int i = 0; i < m_entries.size(); ++i)
            if (m_loaded.value(i) && thumb::ThumbnailCache::keyFor(m_entries.at(i).hash, m_entries.at(i).path) == key)
                setIcon(i, true);
    });
}

void ViewerFilmstrip::setEntries(const QVector<Entry> &entries)
{
    m_entries = entries;
    m_loaded = QVector<bool>(entries.size(), false);
    clear();
    for (int i = 0; i < entries.size(); ++i) {
        auto *item = new QListWidgetItem(this);
        item->setSizeHint(QSize(kStripPx + 10, kStripPx + 10));
        item->setToolTip(QFileInfo(entries.at(i).path).fileName());
    }
    loadVisible();
}

void ViewerFilmstrip::updateEntry(int index, const Entry &entry)
{
    if (index < 0 || index >= m_entries.size())
        return;
    m_entries[index] = entry;
    if (m_loaded.value(index))
        setIcon(index, true);
}

void ViewerFilmstrip::setCurrent(int index)
{
    if (index < 0 || index >= count())
        return;
    setCurrentRow(index);
    scrollToItem(item(index), QAbstractItemView::PositionAtCenter);
    loadVisible();
}

void ViewerFilmstrip::resizeEvent(QResizeEvent *event)
{
    QListWidget::resizeEvent(event);
    loadVisible();
}

void ViewerFilmstrip::loadVisible()
{
    if (!m_thumbnails || m_entries.isEmpty())
        return;
    const QRect view = viewport()->rect();
    for (int i = 0; i < count(); ++i) {
        if (m_loaded.at(i))
            continue;
        const QRect r = visualItemRect(item(i));
        if (r.right() < view.left() - kStripPx * 4 || r.left() > view.right() + kStripPx * 4)
            continue;
        m_loaded[i] = true;
        setIcon(i, false);
    }
}

void ViewerFilmstrip::setIcon(int row, bool force)
{
    Q_UNUSED(force);
    const Entry &e = m_entries.at(row);
    const QPixmap thumb = m_thumbnails ? m_thumbnails->thumbnail(e.hash, e.path, thumb::ThumbnailCache::kGridPx)
                                       : QPixmap();
    if (thumb.isNull())
        return;   // on its way: ready() sets it
    // Square, cropped to the middle, then the marks.
    const qreal dpr = devicePixelRatioF();
    const int side = int(kStripPx * dpr);
    QPixmap out(side, side);
    out.fill(Qt::transparent);
    {
        QPainter p(&out);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QPixmap scaled = thumb.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        p.setOpacity(e.rejected ? 0.35 : 1.0);
        p.drawPixmap(0, 0, scaled, (scaled.width() - side) / 2, (scaled.height() - side) / 2, side, side);
        p.setOpacity(1.0);
        if (e.bestShot) {
            const QIcon star = icons::icon(icons::Id::Star, icons::Ink::Viewer);
            const int s = side / 3;
            star.paint(&p, QRect(side - s - 2, 2, s, s), Qt::AlignCenter, QIcon::Normal, QIcon::On);
        }
    }
    out.setDevicePixelRatio(dpr);
    item(row)->setIcon(QIcon(out));
}

// ---------------------------------------------------------------- navigator

ViewerNavigator::ViewerNavigator(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(168, 126);
    setCursor(Qt::PointingHandCursor);
    hide();
}

void ViewerNavigator::setImage(const QImage &image)
{
    m_small = image.isNull() ? QImage()
                             : image.scaled(QSize(width() - 8, height() - 8) * devicePixelRatioF(),
                                            Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_small.setDevicePixelRatio(devicePixelRatioF());
    update();
}

void ViewerNavigator::setVisiblePart(const QRectF &part)
{
    m_part = part.intersected(QRectF(0, 0, 1, 1));
    update();
}

QRectF ViewerNavigator::pictureRect() const
{
    if (m_small.isNull())
        return {};
    const QSizeF s = QSizeF(m_small.size()) / m_small.devicePixelRatio();
    return QRectF(QPointF((width() - s.width()) / 2.0, (height() - s.height()) / 2.0), s);
}

void ViewerNavigator::paintEvent(QPaintEvent *)
{
    const ThemeColors &c = ThemeManager::instance().colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QColor ground = c.viewerChrome;
    ground.setAlpha(225);
    p.setPen(QPen(c.viewerChromeMuted, 1));
    p.setBrush(ground);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
    const QRectF pic = pictureRect();
    if (pic.isEmpty())
        return;
    p.drawImage(pic.topLeft(), m_small);
    // Dim what's off screen, outline what's on it.
    const QRectF box(pic.left() + m_part.left() * pic.width(), pic.top() + m_part.top() * pic.height(),
                     m_part.width() * pic.width(), m_part.height() * pic.height());
    QPainterPath outside;
    outside.addRect(pic);
    QPainterPath inside;
    inside.addRect(box);
    p.fillPath(outside.subtracted(inside), QColor(0, 0, 0, 110));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(c.accent, 2));
    p.drawRect(box);
}

void ViewerNavigator::centreAt(const QPointF &pos)
{
    const QRectF pic = pictureRect();
    if (pic.isEmpty())
        return;
    emit centreRequested(QPointF(std::clamp((pos.x() - pic.left()) / pic.width(), 0.0, 1.0),
                                 std::clamp((pos.y() - pic.top()) / pic.height(), 0.0, 1.0)));
}

void ViewerNavigator::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        centreAt(event->position());
}

void ViewerNavigator::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons() & Qt::LeftButton)
        centreAt(event->position());
}

} // namespace pl
