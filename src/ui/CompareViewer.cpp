#include "ui/CompareViewer.h"

#include "raw/RawPreview.h"
#include "settings/Settings.h"
#include "ui/Theme.h"
#include "ui/ThemeManager.h"
#include "ui/ViewerParts.h"

#include <QGuiApplication>
#include <QHBoxLayout>
#include <QMenu>
#include <QScreen>
#include <QToolButton>

#include <QFutureWatcher>
#include <QGridLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtConcurrent>

#include <algorithm>
#include <cmath>

namespace pl {

// One photo of the comparison: draws its picture at the shared zoom and spot.
class ComparePane : public QWidget
{
public:
    ComparePane(CompareViewer *viewer, const QString &path) : QWidget(viewer), m_viewer(viewer)
    {
        setMouseTracking(true);
        setMinimumSize(200, 150);
        setCursor(Qt::OpenHandCursor);
        auto *watcher = new QFutureWatcher<QImage>(this);
        connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher] {
            m_image = watcher->result();
            m_loaded = true;
            watcher->deleteLater();
            update();
        });
        watcher->setFuture(QtConcurrent::run([path] {
            QImageReader reader(path);
            reader.setAutoTransform(true);
            QImage image = reader.read();
            if (image.isNull() && raw::isAvailable())
                image = raw::extractPreview(path, 0);
            return image;
        }));
    }

    bool hasImage() const { return !m_image.isNull(); }
    // Its caption, over its bottom edge.
    void setCaption(QLabel *caption)
    {
        m_caption = caption;
        caption->setParent(this);
        placeCaption();
    }
    void placeCaption()
    {
        if (!m_caption)
            return;
        // One line when it fits; wrap only when the pane is too narrow for it.
        m_caption->setWordWrap(false);
        const int natural = m_caption->sizeHint().width();
        m_caption->setWordWrap(true);
        const int w = std::min(natural, std::max(60, width() - 16));
        m_caption->resize(w, m_caption->heightForWidth(w));
        m_caption->move((width() - m_caption->width()) / 2, height() - m_caption->height() - 10);
        m_caption->raise();
    }

    // Device pixels per image pixel that fit the picture in the pane.
    double fitScale() const
    {
        if (m_image.isNull())
            return 1.0;
        const double dpr = devicePixelRatioF();
        return std::min(width() * dpr / m_image.width(), height() * dpr / m_image.height());
    }
    double scale() const { return m_viewer->m_fit ? fitScale() : m_viewer->m_scale; }

    // A point in the pane as a fraction of the picture.
    QPointF toPicture(QPointF at) const
    {
        if (m_image.isNull())
            return {0.5, 0.5};
        const double s = scale() / devicePixelRatioF();   // widget pixels per image pixel
        const QPointF centre(width() / 2.0, height() / 2.0);
        const QPointF spot = m_viewer->m_fit ? QPointF(0.5, 0.5) : m_viewer->m_spot;
        return {spot.x() + (at.x() - centre.x()) / (s * m_image.width()),
                spot.y() + (at.y() - centre.y()) / (s * m_image.height())};
    }
    QSizeF imageSize() const { return m_image.size(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        // The photo background chosen in View > Appearance.
        const ThemeColors &tone = ThemeManager::instance().colors();
        p.fillRect(rect(), tone.viewerCanvas);
        if (m_image.isNull()) {
            p.setPen(tone.viewerText);
            p.drawText(rect(), Qt::AlignCenter, m_loaded ? tr("Preview unavailable") : tr("Loading…"));
            return;
        }
        p.setRenderHint(QPainter::SmoothPixmapTransform, scale() < 1.0);
        const double s = scale() / devicePixelRatioF();
        const QPointF spot = m_viewer->m_fit ? QPointF(0.5, 0.5) : m_viewer->m_spot;
        const QSizeF shown(m_image.width() * s, m_image.height() * s);
        const QPointF topLeft(width() / 2.0 - spot.x() * shown.width(), height() / 2.0 - spot.y() * shown.height());
        p.drawImage(QRectF(topLeft, shown), m_image);
        if (m_viewer->m_panes.value(m_viewer->m_active) == this && m_viewer->m_panes.size() > 1) {
            p.setPen(QPen(tone.accent, 3));
            p.setBrush(Qt::NoBrush);
            p.drawRect(rect().adjusted(1, 1, -2, -2));
        }
    }

    void enterEvent(QEnterEvent *) override
    {
        m_viewer->setActive(this);   // the frame follows the pointer
    }

    void resizeEvent(QResizeEvent *) override { placeCaption(); }

    void wheelEvent(QWheelEvent *event) override
    {
        const double steps = event->angleDelta().y() / 120.0;
        if (steps != 0)
            m_viewer->zoomAt(this, std::pow(1.25, steps), event->position());
        event->accept();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_dragFrom = event->position();
            setCursor(Qt::ClosedHandCursor);
        }
    }
    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!(event->buttons() & Qt::LeftButton) || m_viewer->m_fit)
            return;
        m_viewer->panBy(this, event->position() - m_dragFrom);
        m_dragFrom = event->position();
    }
    void mouseReleaseEvent(QMouseEvent *) override { setCursor(Qt::OpenHandCursor); }
    void mouseDoubleClickEvent(QMouseEvent *event) override { m_viewer->toggleOneToOne(this, event->position()); }

private:
    CompareViewer *m_viewer;
    QImage m_image;
    bool m_loaded = false;
    QPointF m_dragFrom;
    QLabel *m_caption = nullptr;
};

CompareViewer::CompareViewer(const QVector<ImageViewer::Item> &items, const QList<int> &indexes, QWidget *parent)
    : QDialog(parent), m_indexes(indexes), m_items(items)
{
    setObjectName(QStringLiteral("compareViewer"));   // views.qss
    makeViewerWindow(this);   // a dialog can't go full screen on some window managers
    setWindowTitle(tr("Compare %1 Photos").arg(items.size()));
    setAttribute(Qt::WA_DeleteOnClose);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] {
        for (ComparePane *pane : std::as_const(m_panes))
            pane->update();
    });

    // ---- The top bar: what this is, the zoom, full screen, close.
    auto *top = new QFrame(this);
    top->setObjectName(QStringLiteral("viewerBar"));
    auto *title = new QLabel(windowTitle(), top);
    title->setObjectName(QStringLiteral("viewerTitle"));
    m_zoom = viewerButton(icons::Id::Identify, tr("Fit"), tr("Zoom them all: fit, or a set size (A, 0, the wheel)"), top);
    m_zoom->setIcon(QIcon());
    m_zoom->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_zoom->setPopupMode(QToolButton::InstantPopup);
    auto *zoomMenu = new QMenu(m_zoom);
    zoomMenu->addAction(tr("Fit to Window"), this, [this] { setView(true, m_scale, {0.5, 0.5}); });
    for (int pct : {50, 100, 200, 400})
        zoomMenu->addAction(tr("%1%").arg(pct), this, [this, pct] { setView(false, pct / 100.0, m_fit ? QPointF(0.5, 0.5) : m_spot); });
    m_zoom->setMenu(zoomMenu);
    auto *fullScreen = viewerButton(icons::Id::FullScreen, QString(), tr("Full screen, or back (F11)"), top, true);
    connect(fullScreen, &QToolButton::clicked, this, [this] { toggleViewerFullScreen(this, m_windowed); });
    auto *closeButton = viewerButton(icons::Id::Close, QString(), tr("Close (Esc)"), top, true);
    connect(closeButton, &QToolButton::clicked, this, &QDialog::close);
    auto *topRow = new QHBoxLayout(top);
    topRow->setContentsMargins(10, 4, 6, 4);
    topRow->addWidget(title, 1);
    topRow->addWidget(m_zoom);
    topRow->addWidget(fullScreen);
    topRow->addWidget(closeButton);

    // ---- The photos, each with its caption over its bottom edge.
    auto *grid = new QGridLayout;
    grid->setContentsMargins(4, 4, 4, 4);
    grid->setSpacing(4);
    // Two or three in a row; four as two by two.
    const int columns = items.size() == 4 ? 2 : int(items.size());
    for (int i = 0; i < items.size(); ++i) {
        auto *pane = new ComparePane(this, items.at(i).path);
        auto *caption = new QLabel(this);
        caption->setProperty("compareCaption", true);   // views.qss
        caption->setTextFormat(Qt::RichText);
        caption->setAlignment(Qt::AlignCenter);
        caption->setWordWrap(true);
        caption->setAttribute(Qt::WA_TransparentForMouseEvents);
        pane->setCaption(caption);
        grid->addWidget(pane, i / columns, i % columns);
        m_panes << pane;
        m_captions << caption;
        m_notes << QString();
    }

    // ---- The bottom bar: what to do with the outlined one.
    auto *bottom = new QFrame(this);
    bottom->setObjectName(QStringLiteral("viewerBar"));
    m_rejectButton = viewerButton(icons::Id::Reject, tr("Reject"), tr("Reject the outlined photo, or keep it (R)"), bottom);
    m_rejectButton->setCheckable(true);
    connect(m_rejectButton, &QToolButton::clicked, this, [this] { act(0); });
    m_bestButton = viewerButton(icons::Id::Star, tr("Best Shot"), tr("Star the outlined photo, or not (B)"), bottom);
    m_bestButton->setCheckable(true);
    connect(m_bestButton, &QToolButton::clicked, this, [this] { act(1); });
    m_nameButton = viewerButton(icons::Id::Name, tr("Name"), tr("Name the outlined photo (N)"), bottom);
    connect(m_nameButton, &QToolButton::clicked, this, [this] { act(2); });
    auto *hint = new QLabel(tr("The wheel zooms them together · drag to pan · A or a double-click: 1:1 at the "
                               "pointer · the outlined photo is the one acted on"),
                            bottom);
    hint->setProperty("viewerMuted", true);
    hint->setWordWrap(true);
    hint->setMinimumWidth(1);
    auto *bottomRow = new QHBoxLayout(bottom);
    bottomRow->setContentsMargins(8, 4, 10, 4);
    bottomRow->addWidget(m_rejectButton);
    bottomRow->addWidget(m_bestButton);
    bottomRow->addWidget(m_nameButton);
    bottomRow->addSpacing(12);
    bottomRow->addWidget(hint, 1);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(top);
    layout->addLayout(grid, 1);
    layout->addWidget(bottom);
    refreshCaptions();
    updateButtons();
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QSize avail = screen->availableSize();
        resize(std::min(1500, avail.width() * 9 / 10), std::min(900, avail.height() * 9 / 10));
    } else {
        resize(1500, 900);
    }
}

QList<KeyHint> CompareViewer::keys()
{
    return {
        {tr("Wheel"), tr("Zoom them all, round the pointer.")},
        {QStringLiteral("A"), tr("Actual pixels at the pointer, or back to fit.")},
        {tr("0 or F"), tr("Fit them all.")},
        {QStringLiteral("R"), tr("Reject the outlined photo, or keep it.")},
        {QStringLiteral("B"), tr("Star the outlined photo as a best shot, or not.")},
        {QStringLiteral("N"), tr("Name the outlined photo.")},
        {QStringLiteral("F11"), tr("Full screen, or back.")},
        {QStringLiteral("Esc"), tr("Close.")},
    };
}

QString CompareViewer::captionText(int index) const
{
    return m_captions.value(index) ? m_captions.at(index)->text() : QString();
}

void CompareViewer::setActive(ComparePane *pane)
{
    const int at = int(m_panes.indexOf(pane));
    if (at < 0 || at == m_active)
        return;
    m_active = at;
    for (ComparePane *p : std::as_const(m_panes))
        p->update();
    updateButtons();
}

void CompareViewer::updateButtons()
{
    const bool any = m_active >= 0 && m_active < m_items.size();
    const ImageViewer::Item none;
    const ImageViewer::Item &it = any ? m_items.at(m_active) : none;
    m_rejectButton->setVisible(any && it.canReject);
    m_rejectButton->setChecked(it.rejected);
    m_rejectButton->setText(it.rejected ? tr("Rejected — Keep") : tr("Reject"));
    m_bestButton->setVisible(any);
    m_bestButton->setChecked(it.bestShot);
    m_nameButton->setVisible(any && it.canName);
}

void CompareViewer::act(int action)
{
    if (m_active < 0 || m_active >= m_items.size())
        return;
    const ImageViewer::Item &it = m_items.at(m_active);
    const int index = m_indexes.at(m_active);
    if (action == 0 && it.canReject)
        emit rejectToggleRequested(index, !it.rejected);
    else if (action == 1)
        emit bestToggleRequested(index, !it.bestShot);
    else if (action == 2 && it.canName)
        emit nameRequested(index);
    updateButtons();   // the owner's updateItem() sets them for real
}

void CompareViewer::updateZoomText()
{
    m_zoom->setText(m_fit ? tr("Fit") : tr("%1%").arg(std::lround(m_scale * 100)));
}

void CompareViewer::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    Settings *settings = ImageViewer::sharedSettings();
    if (m_restored || !settings)
        return;
    m_restored = true;
    const QByteArray geometry = settings->compareGeometry();
    if (!geometry.isEmpty())
        restoreGeometry(geometry);
}

void CompareViewer::hideEvent(QHideEvent *event)
{
    if (Settings *settings = ImageViewer::sharedSettings(); settings && !event->spontaneous() && !isFullScreen())
        settings->setCompareGeometry(saveGeometry());
    QDialog::hideEvent(event);
}

void CompareViewer::refreshCaptions()
{
    for (int i = 0; i < m_items.size(); ++i) {
        const ImageViewer::Item &it = m_items.at(i);
        QStringList marks;
        if (it.rejected)
            marks << QStringLiteral("<span style='color:#FF8A80'>%1</span>").arg(tr("✕ Rejected"));
        if (it.bestShot)
            marks << QStringLiteral("<span style='color:#E8B52C'>%1</span>").arg(tr("★ Best shot"));
        if (!m_notes.at(i).isEmpty())
            marks << m_notes.at(i).toHtmlEscaped();
        m_captions[i]->setText(QStringLiteral("<b>%1</b>%2").arg(
            it.title.toHtmlEscaped(),
            marks.isEmpty() ? QString() : QStringLiteral(" · ") + marks.join(QStringLiteral(" · "))));
        m_panes[i]->placeCaption();
    }
    updateButtons();
}

void CompareViewer::updateItem(int index, const ImageViewer::Item &item, const QString &note)
{
    const int at = m_indexes.indexOf(index);
    if (at < 0)
        return;
    m_items[at] = item;
    if (!note.isNull())
        m_notes[at] = note;
    refreshCaptions();
}

void CompareViewer::setNote(int index, const QString &note)
{
    const int at = m_indexes.indexOf(index);
    if (at < 0)
        return;
    m_notes[at] = note;
    refreshCaptions();
}

void CompareViewer::setView(bool fit, double scale, QPointF spot)
{
    m_fit = fit;
    m_scale = std::clamp(scale, 0.02, 16.0);
    m_spot = QPointF(std::clamp(spot.x(), 0.0, 1.0), std::clamp(spot.y(), 0.0, 1.0));
    for (ComparePane *pane : std::as_const(m_panes))
        pane->update();
    if (m_zoom)
        updateZoomText();
}

ComparePane *CompareViewer::paneUnderPointer() const
{
    for (ComparePane *pane : m_panes) {
        if (pane->rect().contains(pane->mapFromGlobal(QCursor::pos())))
            return pane;
    }
    return nullptr;
}

void CompareViewer::zoomAt(ComparePane *pane, double factor, QPointF at)
{
    if (!pane->hasImage())
        return;
    // The picture point under the pointer stays put.
    const QPointF before = pane->toPicture(at);
    const double scale = pane->scale() * factor;
    if (scale <= pane->fitScale()) {
        setView(true, m_scale, {0.5, 0.5});
        return;
    }
    m_fit = false;
    m_scale = std::min(scale, 16.0);
    const double s = m_scale / pane->devicePixelRatioF();
    const QPointF centre(pane->width() / 2.0, pane->height() / 2.0);
    const QSizeF size = pane->imageSize();
    setView(false, m_scale, {before.x() - (at.x() - centre.x()) / (s * size.width()),
                             before.y() - (at.y() - centre.y()) / (s * size.height())});
}

void CompareViewer::toggleOneToOne(ComparePane *pane, QPointF at)
{
    if (!pane || !pane->hasImage())
        return;
    if (!m_fit) {
        setView(true, m_scale, {0.5, 0.5});
        return;
    }
    const QPointF spot = pane->toPicture(at);
    setView(false, 1.0, spot);
}

void CompareViewer::panBy(ComparePane *pane, QPointF delta)
{
    if (!pane->hasImage())
        return;
    const double s = m_scale / pane->devicePixelRatioF();
    const QSizeF size = pane->imageSize();
    setView(false, m_scale, {m_spot.x() - delta.x() / (s * size.width()), m_spot.y() - delta.y() / (s * size.height())});
}

void CompareViewer::keyPressEvent(QKeyEvent *event)
{
    ComparePane *pane = paneUnderPointer();
    if (pane)
        setActive(pane);
    else
        pane = m_panes.value(m_active);
    const int at = int(m_panes.indexOf(pane));
    switch (event->key()) {
    case Qt::Key_A:
        if (pane)
            toggleOneToOne(pane, pane->mapFromGlobal(QCursor::pos()));
        return;
    case Qt::Key_0:
    case Qt::Key_F:
        setView(true, m_scale, {0.5, 0.5});
        return;
    case Qt::Key_R:
        if (at >= 0 && m_items.at(at).canReject)
            emit rejectToggleRequested(m_indexes.at(at), !m_items.at(at).rejected);
        return;
    case Qt::Key_B:
        if (at >= 0)
            emit bestToggleRequested(m_indexes.at(at), !m_items.at(at).bestShot);
        return;
    case Qt::Key_N:
        if (at >= 0 && m_items.at(at).canName)
            emit nameRequested(m_indexes.at(at));
        return;
    case Qt::Key_F11:
        toggleViewerFullScreen(this, m_windowed);
        return;
    default:
        QDialog::keyPressEvent(event);
    }
}

} // namespace pl
