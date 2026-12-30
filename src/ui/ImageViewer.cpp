#include "ui/ImageViewer.h"

#include "util/TaxonNames.h"

#include "raw/RawPreview.h"
#include "scan/Exif.h"
#include "settings/Settings.h"
#include "thumb/ThumbnailCache.h"
#include "ui/FlowLayout.h"
#include "ui/IdentifyPanel.h"
#include "ui/PhotoPanel.h"
#include "ui/RevealFile.h"
#include "ui/ThemeManager.h"
#include "ui/ViewerParts.h"

#include <QAction>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLocale>
#include <QMenu>
#include <QMetaMethod>
#include <QToolButton>
#include <QtConcurrent>

#include <QDesktopServices>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPushButton>
#include <QRubberBand>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QWheelEvent>

#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace pl {

// The photo, drawn at any zoom without ever holding a magnified copy: zoomed
// in, only the part on screen is drawn, straight from the original; zoomed
// out, one copy the size it's shown at is kept. (Scaling the whole photo up
// would need gigabytes at high zoom.)
class ImageCanvas : public QWidget
{
public:
    explicit ImageCanvas(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_OpaquePaintEvent);   // paintEvent fills it all
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

    // The background behind the photo and the colour of messages on it
    // (View > Appearance > Photo background).
    void setTone(const QColor &background, const QColor &text)
    {
        m_background = background;
        m_text = text;
        update();
    }

    void setImage(const QImage &image)
    {
        m_image = image;
        m_reduced = QImage();
        m_message.clear();
        update();
    }
    void setMessage(const QString &message)
    {
        m_image = QImage();
        m_reduced = QImage();
        m_message = message;
        update();
    }
    // Device pixels per image pixel.
    void setScale(double scale)
    {
        if (scale != m_scale)
            m_reduced = QImage();
        m_scale = scale;
        update();
    }
    // The photo's size on screen, in logical pixels.
    QSize logicalImageSize() const
    {
        if (m_image.isNull())
            return {};
        const qreal dpr = devicePixelRatioF();
        return QSize(std::max(1, int(std::lround(m_image.width() * m_scale / dpr))),
                     std::max(1, int(std::lround(m_image.height() * m_scale / dpr))));
    }
    // Where it starts in the canvas: centred when smaller than it.
    QPoint imageOffset() const
    {
        const QSize s = logicalImageSize();
        return QPoint((width() - s.width()) / 2, (height() - s.height()) / 2);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPainter p(this);
        p.fillRect(event->rect(), m_background);
        if (m_image.isNull()) {
            p.setPen(m_text);
            p.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap, m_message);
            return;
        }
        const QRect target(imageOffset(), logicalImageSize());
        const QRect exposed = event->rect() & target;
        if (exposed.isEmpty())
            return;
        if (m_scale < 1.0) {
            // Smaller than the photo: one smoothly reduced copy, drawn 1:1.
            const qreal dpr = devicePixelRatioF();
            const QSize device(std::max(1, int(std::lround(m_image.width() * m_scale))),
                               std::max(1, int(std::lround(m_image.height() * m_scale))));
            if (m_reduced.size() != device) {
                m_reduced = m_image.scaled(device, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                m_reduced.setDevicePixelRatio(dpr);
            }
            p.drawImage(target.topLeft(), m_reduced);
            return;
        }
        // Actual pixels or closer: just the exposed part, crisp.
        const double perLogical = m_scale / devicePixelRatioF();   // logical px per image px
        const QRectF source((exposed.left() - target.left()) / perLogical,
                            (exposed.top() - target.top()) / perLogical,
                            exposed.width() / perLogical, exposed.height() / perLogical);
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.drawImage(QRectF(exposed), m_image, source);
    }

private:
    QImage m_image;
    mutable QImage m_reduced;
    QString m_message;
    double m_scale = 1.0;
    QColor m_background = QColor(0x12, 0x14, 0x17);
    QColor m_text = Qt::white;
};

namespace {
Settings *g_settings = nullptr;
thumb::ThumbnailCache *g_thumbnails = nullptr;

QLabel *markLabel(QWidget *parent)
{
    auto *l = new QLabel(parent);
    l->setProperty("viewerMark", true);   // views.qss
    l->hide();
    return l;
}

QFrame *bar(QWidget *parent)
{
    auto *f = new QFrame(parent);
    f->setObjectName(QStringLiteral("viewerBar"));   // views.qss
    return f;
}
} // namespace

void ImageViewer::setShared(Settings *settings, thumb::ThumbnailCache *thumbnails)
{
    g_settings = settings;
    g_thumbnails = thumbnails;
}

Settings *ImageViewer::sharedSettings()
{
    return g_settings;
}

ImageViewer::ImageViewer(QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("imageViewer"));   // views.qss
    makeViewerWindow(this);   // a dialog can't go full screen on some window managers
    setWindowTitle(tr("Photo"));
    setModal(false);

    m_image = new ImageCanvas(this);

    m_scroll = new QScrollArea(this);
    m_scroll->setWidget(m_image);
    m_scroll->setFrameShape(QFrame::NoFrame);
    // Dragging and the navigator move it: no scroll bars over the photo.
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // The image label is sized by rescale(): the picture, or the viewport if
    // that's bigger (so a small picture stays centred).
    m_scroll->setWidgetResizable(false);
    m_scroll->setAlignment(Qt::AlignCenter);
    m_scroll->viewport()->installEventFilter(this);
    m_scroll->viewport()->setMouseTracking(true);
    applyTone();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] {
        applyTone();
        updateRejectButton();
    });

    // ---- The top bar: what it is, where in the set, its marks, the zoom.
    QFrame *top = bar(this);
    m_title = new QLabel(top);
    m_title->setObjectName(QStringLiteral("viewerTitle"));
    m_title->setTextFormat(Qt::PlainText);
    m_title->setMinimumWidth(1);
    m_counter = new QLabel(top);
    m_counter->setProperty("viewerMuted", true);
    m_bestMark = markLabel(top);
    m_bestMark->setText(tr("★ Best shot"));
    m_bestMark->setProperty("tone", QStringLiteral("gold"));
    m_rejectMark = markLabel(top);
    m_rejectMark->setText(tr("✕ Rejected"));
    m_rejectMark->setProperty("tone", QStringLiteral("error"));
    m_inatMark = markLabel(top);
    m_inatMark->setText(tr("On iNaturalist"));
    m_inatMark->setProperty("tone", QStringLiteral("ok"));

    m_zoom = viewerButton(icons::Id::Identify, tr("Fit"), tr("Zoom: fit to the window, or a set size (A, +, −, 0)"),
                          top);
    m_zoom->setIcon(QIcon());
    m_zoom->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_zoom->setPopupMode(QToolButton::InstantPopup);
    auto *zoomMenu = new QMenu(m_zoom);
    zoomMenu->addAction(tr("Fit to Window"), this, [this] {
        m_spot = QPointF(0.5, 0.5);
        zoomTo(0, viewportCenter());
    });
    for (int pct : {50, 100, 200, 400})
        zoomMenu->addAction(tr("%1%").arg(pct), this, [this, pct] { zoomTo(pct / 100.0, viewportCenter()); });
    m_zoom->setMenu(zoomMenu);

    m_panelButton = viewerButton(icons::Id::Panel, tr("Details"), tr("Show or hide the photo's details (P)"), top);
    m_panelButton->setCheckable(true);
    m_panelButton->setChecked(true);
    connect(m_panelButton, &QToolButton::clicked, this, [this](bool on) {
        setPanelShown(on);
        emit panelShownChanged(on);
    });
    m_filmstripButton = viewerButton(icons::Id::Filmstrip, tr("Strip"),
                                     tr("Show or hide the strip of thumbnails (T)"), top);
    m_filmstripButton->setCheckable(true);
    connect(m_filmstripButton, &QToolButton::clicked, this, [this](bool on) { setFilmstripShown(on); });
    auto *fullScreen = viewerButton(icons::Id::FullScreen, QString(), tr("Full screen, or back (F11)"), top, true);
    connect(fullScreen, &QToolButton::clicked, this, [this] { toggleViewerFullScreen(this, m_windowed); });
    auto *closeButton = viewerButton(icons::Id::Close, QString(), tr("Close (Esc)"), top, true);
    connect(closeButton, &QToolButton::clicked, this, &QDialog::close);

    auto *topRow = new QHBoxLayout(top);
    topRow->setContentsMargins(10, 4, 6, 4);
    topRow->setSpacing(8);
    topRow->addWidget(m_title, 1);
    topRow->addWidget(m_counter);
    topRow->addWidget(m_bestMark);
    topRow->addWidget(m_rejectMark);
    topRow->addWidget(m_inatMark);
    topRow->addSpacing(8);
    topRow->addWidget(m_zoom);
    topRow->addWidget(m_panelButton);
    topRow->addWidget(m_filmstripButton);
    topRow->addWidget(fullScreen);
    topRow->addWidget(closeButton);

    // ---- The bottom bar: what can be done with it.
    QFrame *bottom = bar(this);
    m_bestShot = viewerButton(icons::Id::Star, tr("Best Shot"), QString(), bottom);
    m_bestShot->setCheckable(true);
    m_bestShot->hide();
    connect(m_bestShot, &QToolButton::clicked, this, [this] {
        if (m_items.isEmpty())
            return;
        const Item &item = m_items.at(m_index);
        if (item.captureId > 0 && item.canBestShot)
            emit bestShotToggleRequested(item.captureId, !item.bestShot);
        updateBestShotButton();   // the owner's markBestShot() sets it for real
    });

    m_viewOnMap = viewerButton(icons::Id::Pin, tr("Map"), tr("See where it was taken, on OpenStreetMap (L)"),
                               bottom);
    m_viewOnMap->hide();
    connect(m_viewOnMap, &QToolButton::clicked, this, &ImageViewer::openMap);
    m_setLocation = viewerButton(icons::Id::PinAdd, tr("Set Location…"),
                                 tr("It has no location: set one on a map (L)"), bottom);
    m_setLocation->hide();
    connect(m_setLocation, &QToolButton::clicked, this, &ImageViewer::requestLocation);

    m_reject = viewerButton(icons::Id::Reject, tr("Reject"), QString(), bottom);
    m_reject->setCheckable(true);
    m_reject->hide();
    connect(m_reject, &QToolButton::clicked, this, &ImageViewer::toggleReject);

    m_name = viewerButton(icons::Id::Name, tr("Name"),
                          tr("Name this photo, and the photos after it up to the next named one (N)"), bottom);
    m_name->hide();
    connect(m_name, &QToolButton::clicked, this, [this] {
        if (!m_items.isEmpty() && m_items.at(m_index).canName)
            emit nameRequested(m_index);
    });

    m_identifyButton = viewerButton(icons::Id::Identify, tr("Identify"),
                                    tr("Ask iNaturalist's computer vision what this photo shows (I). "
                                       "Shift+drag round something small first to ask about just that "
                                       "part. The photo is sent to be scored, not posted."),
                                    bottom);
    m_identifyButton->hide();
    connect(m_identifyButton, &QToolButton::clicked, this, &ImageViewer::identify);

    m_openFolder = viewerButton(icons::Id::Folder, tr("Open in File Manager"),
                                tr("Show the file in its folder (O)"), bottom);
    connect(m_openFolder, &QToolButton::clicked, this, [this] {
        if (!m_items.isEmpty())
            revealInFileManager(m_items.at(m_index).path);
    });
    m_showInLibrary = viewerButton(icons::Id::Library, tr("Show in Library"),
                                   tr("Close the viewer and select the photo in All Library Photos"), bottom);
    m_showInLibrary->hide();
    connect(m_showInLibrary, &QToolButton::clicked, this, [this] {
        if (m_items.isEmpty() || m_items.at(m_index).captureId <= 0)
            return;
        const qint64 id = m_items.at(m_index).captureId;
        close();
        emit showInLibraryRequested(id);
    });
    m_copy = viewerButton(icons::Id::Copy, tr("Copy"), tr("Copy the photo, to paste elsewhere (Ctrl+C)"), bottom);
    connect(m_copy, &QToolButton::clicked, this, &ImageViewer::copyImage);

    auto *bottomRow = new FlowLayout(bottom, 4, 2);
    bottomRow->setContentsMargins(8, 4, 8, 4);
    for (QToolButton *b : {m_bestShot, m_viewOnMap, m_setLocation, m_reject, m_name, m_identifyButton,
                           m_openFolder, m_showInLibrary, m_copy})
        bottomRow->addWidget(b);

    // ---- Over the canvas: back and forward at the edges, the navigator.
    m_prevEdge = viewerButton(icons::Id::Previous, QString(), tr("The photo before (←)"), m_scroll, true);
    m_nextEdge = viewerButton(icons::Id::Next, QString(), tr("The photo after (→)"), m_scroll, true);
    for (QToolButton *edge : {m_prevEdge, m_nextEdge}) {
        edge->setProperty("viewerEdge", true);
        edge->setIconSize(QSize(28, 28));
        edge->setFixedSize(44, 64);
        edge->hide();
    }
    connect(m_prevEdge, &QToolButton::clicked, this, [this] { step(-1); });
    connect(m_nextEdge, &QToolButton::clicked, this, [this] { step(1); });
    m_edgeTimer = new QTimer(this);
    m_edgeTimer->setSingleShot(true);
    m_edgeTimer->setInterval(1600);
    connect(m_edgeTimer, &QTimer::timeout, this, [this] {
        if (m_prevEdge->underMouse() || m_nextEdge->underMouse()) {
            m_edgeTimer->start();
            return;
        }
        m_prevEdge->hide();
        m_nextEdge->hide();
    });

    m_navigator = new ViewerNavigator(m_scroll);
    connect(m_navigator, &ViewerNavigator::centreRequested, this, [this](QPointF at) {
        m_spot = at;
        rescale();
    });
    connect(m_scroll->horizontalScrollBar(), &QScrollBar::valueChanged, this, &ImageViewer::updateNavigator);
    connect(m_scroll->verticalScrollBar(), &QScrollBar::valueChanged, this, &ImageViewer::updateNavigator);

    // ---- The details at the right (and Identify, when asked).
    m_side = new QWidget(this);
    m_side->setObjectName(QStringLiteral("viewerSide"));   // views.qss
    m_side->setAttribute(Qt::WA_StyledBackground);
    m_panel = new PhotoPanel(m_side);
    m_panel->setOnDark(true);   // the viewer's colours, in either theme
    m_panel->setWidthChars(32);
    m_identifyHeader = new QWidget(m_side);
    m_identifyTitle = new QLabel(m_identifyHeader);
    m_identifyTitle->setObjectName(QStringLiteral("viewerSideTitle"));
    m_identifyTitle->setWordWrap(true);
    m_identifyTitle->setMinimumWidth(1);
    auto *back = new QPushButton(tr("Back to Details"), m_identifyHeader);
    back->setFocusPolicy(Qt::NoFocus);
    back->setAutoDefault(false);
    back->setToolTip(tr("Close the suggestions (Esc)"));
    connect(back, &QPushButton::clicked, this, &ImageViewer::closeIdentify);
    auto *identifyRow = new QHBoxLayout(m_identifyHeader);
    identifyRow->setContentsMargins(0, 0, 0, 0);
    identifyRow->addWidget(m_identifyTitle, 1);
    identifyRow->addWidget(back, 0, Qt::AlignTop);
    m_identifyHeader->hide();
    auto *sideLayout = new QVBoxLayout(m_side);
    sideLayout->setContentsMargins(8, 8, 8, 8);
    sideLayout->addWidget(m_identifyHeader);
    sideLayout->addWidget(m_panel);
    sideLayout->addStretch(1);
    // As wide as the panel wants (it follows the text size).
    m_side->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);

    // ---- The strip.
    m_filmstrip = new ViewerFilmstrip(this);
    connect(m_filmstrip, &ViewerFilmstrip::picked, this, [this](int row) {
        if (row < 0 || row >= m_items.size() || row == m_index)
            return;
        m_index = row;
        showCurrent();
    });
    m_filmstrip->hide();

    m_band = new QRubberBand(QRubberBand::Rectangle, m_scroll->viewport());

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(top);
    auto *picture = new QHBoxLayout;
    picture->setSpacing(0);
    picture->addWidget(m_scroll, 1);
    picture->addWidget(m_side);
    layout->addLayout(picture, 1);
    layout->addWidget(m_filmstrip);
    layout->addWidget(bottom);

    // The shortcuts no single key covers.
    auto *copy = new QAction(this);
    copy->setShortcut(QKeySequence::Copy);
    connect(copy, &QAction::triggered, this, &ImageViewer::copyImage);
    addAction(copy);

    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QSize s = screen->availableSize();
        resize(s.width() * 4 / 5, s.height() * 4 / 5);
    } else {
        resize(1000, 750);
    }
    setThumbnails(g_thumbnails);
    if (g_settings) {
        m_panelShown = g_settings->gridPanelShown();
        m_panelButton->setChecked(m_panelShown);
    }
    m_filmstripButton->setChecked(!g_settings || g_settings->viewerFilmstripShown());
    updateSide();
}

void ImageViewer::setThumbnails(thumb::ThumbnailCache *thumbnails)
{
    m_thumbnails = thumbnails;
    m_filmstrip->setThumbnails(thumbnails);
    updateFilmstripVisibility();
}

void ImageViewer::setPanelShown(bool shown)
{
    m_panelShown = shown;
    m_panelButton->setChecked(shown);
    if (g_settings)
        g_settings->setGridPanelShown(shown);
    updateSide();
}

bool ImageViewer::filmstripShown() const
{
    return m_filmstrip->isVisibleTo(const_cast<ImageViewer *>(this));
}

void ImageViewer::setFilmstripShown(bool shown)
{
    m_filmstripButton->setChecked(shown);
    if (g_settings)
        g_settings->setViewerFilmstripShown(shown);
    updateFilmstripVisibility();
}

void ImageViewer::updateFilmstripVisibility()
{
    const bool can = m_thumbnails && m_items.size() > 1;
    m_filmstripButton->setVisible(can);
    const bool show = can && m_filmstripButton->isChecked();
    if (show == m_filmstrip->isVisibleTo(this))
        return;
    m_filmstrip->setVisible(show);
    if (show)
        m_filmstrip->setCurrent(m_index);
    QTimer::singleShot(0, this, [this] { rescale(); });
}

void ImageViewer::updateSide()
{
    const bool identifying = m_identify && m_identify->isVisibleTo(this);
    const bool show = m_panelShown || identifying;
    m_identifyHeader->setVisible(identifying);
    m_panel->setVisible(!identifying);
    if (show != m_side->isVisibleTo(this)) {
        m_side->setVisible(show);
        QTimer::singleShot(0, this, [this] { rescale(); });
    }
}

QString ImageViewer::zoomText() const
{
    return m_zoom->text();
}

bool ImageViewer::navigatorShown() const
{
    return m_navigator->isVisibleTo(const_cast<ImageViewer *>(this));
}

void ImageViewer::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    if (m_restored || !g_settings)
        return;
    m_restored = true;
    if (isFullScreen())
        return;   // shown again full screen (toggleViewerFullScreen): not back to the saved window
    const QByteArray geometry = g_settings->viewerGeometry();
    if (!geometry.isEmpty() && restoreGeometry(geometry)) {
        // Kept on a screen that's still there.
        const QRect frame = frameGeometry();
        bool onScreen = false;
        for (QScreen *screen : QGuiApplication::screens())
            onScreen = onScreen || screen->availableGeometry().intersects(frame);
        if (!onScreen && QGuiApplication::primaryScreen())
            move(QGuiApplication::primaryScreen()->availableGeometry().topLeft());
    }
    if (g_settings->viewerFullScreen() && !isFullScreen())
        QTimer::singleShot(0, this, [this] {
            m_windowed = this->geometry();   // where F11 goes back to
            showFullScreen();
        });
}

void ImageViewer::hideEvent(QHideEvent *event)
{
    if (g_settings && !event->spontaneous()) {
        g_settings->setViewerFullScreen(isFullScreen());
        if (!isFullScreen())
            g_settings->setViewerGeometry(saveGeometry());
    }
    m_restored = false;   // shown again: back where it was left
    QDialog::hideEvent(event);
}

void ImageViewer::setItems(const QVector<Item> &items, int startIndex)
{
    m_items = items;
    m_index = qBound(0, startIndex, qMax(0, items.size() - 1));
    QVector<ViewerFilmstrip::Entry> entries;
    entries.reserve(items.size());
    for (const Item &item : items)
        entries.append({item.path, item.hash, item.rejected, item.bestShot});
    m_filmstrip->setEntries(entries);
    updateFilmstripVisibility();
    showCurrent();
}

void ImageViewer::setIdentifyPanel(IdentifyPanel *panel)
{
    m_identify = panel;
    panel->setParent(m_side);
    panel->setMinimumWidth(1);
    panel->hide();
    // Under its header, in place of the details.
    auto *side = static_cast<QVBoxLayout *>(m_side->layout());
    side->insertWidget(side->indexOf(m_panel) + 1, panel, 1);
    connect(panel, &IdentifyPanel::chosen, this, [this](const taxonomy::Taxon &taxon) {
        if (!m_items.isEmpty())
            emit taxonChosen(m_index, taxon);
    });
    updateIdentifyButton();
}

void ImageViewer::identify()
{
    if (!m_identify || m_items.isEmpty() || !m_items.at(m_index).canIdentify || m_current.isNull())
        return;
    const Item &item = m_items.at(m_index);
    inat::IdentifyRequest request;
    request.key = item.path;
    request.path = item.path;
    request.crop = m_selection;
    if (item.hasGps)
        request.lonLat = QPointF(item.longitude, item.latitude);
    if (item.taken.isValid())
        request.date = item.taken;
    m_identify->show();
    m_identifyTitle->setText(m_selection ? tr("What is this part?") : tr("What is it?"));
    updateSide();
    m_identify->identify(request);
}

void ImageViewer::closeIdentify()
{
    if (!m_identify)
        return;
    m_identify->clear();
    m_identify->hide();
    updateSide();
}

void ImageViewer::clearSelection()
{
    m_selecting = false;
    m_selection.reset();
    m_band->hide();
}

QRectF ImageViewer::toPicture(const QRect &viewportRect) const
{
    const QSize logical = m_image->logicalImageSize();
    if (logical.isEmpty())
        return {};
    const QPoint offset = m_image->imageOffset();
    const QPointF scroll(m_scroll->horizontalScrollBar()->value(), m_scroll->verticalScrollBar()->value());
    const QRectF r((viewportRect.left() + scroll.x() - offset.x()) / logical.width(),
                   (viewportRect.top() + scroll.y() - offset.y()) / logical.height(),
                   double(viewportRect.width()) / logical.width(),
                   double(viewportRect.height()) / logical.height());
    return r.intersected(QRectF(0, 0, 1, 1));
}

void ImageViewer::step(int delta)
{
    if (m_items.isEmpty())
        return;
    const int next = m_index + delta;
    if (next < 0 || next >= m_items.size())
        return;
    m_index = next;
    showCurrent();
}

void ImageViewer::showCurrent()
{
    clearSelection();
    if (m_identify && m_identify->isVisible())
        m_identify->clear();
    if (m_items.isEmpty()) {
        m_image->setMessage(tr("No image."));
        m_current = QImage();
        m_title->clear();
        m_counter->clear();
        m_panel->showEmpty(tr("No photo"));
        updateActions();
        updateNavigator();
        return;
    }

    const Item &item = m_items.at(m_index);
    QImageReader reader(item.path);
    reader.setAutoTransform(true);
    m_current = reader.read();

    if (m_current.isNull() && raw::isAvailable()) {
        // QImageReader can't decode camera-RAW formats; fall back to the
        // embedded preview JPEG that RAW files carry (same source the
        // thumbnail cache uses), at full size (no downscale cap).
        m_current = raw::extractPreview(item.path, 0);
    }

    if (m_current.isNull()) {
        m_image->setMessage(tr("Preview unavailable for\n%1").arg(item.path));
        m_image->resize(m_scroll->viewport()->size());
    } else {
        m_image->setImage(m_current);
        rescale();
    }
    m_navigator->setImage(m_current);

    setWindowTitle(item.title.isEmpty() ? tr("Photo") : item.title);
    m_title->setText(windowTitle());
    m_title->setToolTip(item.caption);
    updateCounter();
    updateActions();
    if (m_filmstrip->isVisibleTo(this))
        m_filmstrip->setCurrent(m_index);
    m_prevEdge->setEnabled(m_index > 0);
    m_nextEdge->setEnabled(m_index + 1 < m_items.size());
    loadExif(item.path);
    updatePanel();
    updateNavigator();
}

void ImageViewer::updateActions()
{
    updateBestShotButton();
    updateMapButton();
    updateRejectButton();
    updateNameButton();
    updateIdentifyButton();
    updateMarks();
    const bool any = !m_items.isEmpty();
    m_openFolder->setVisible(any && !m_items.at(m_index).path.isEmpty() && m_items.at(m_index).showFile);
    m_copy->setVisible(any);
    m_copy->setEnabled(!m_current.isNull());
    m_showInLibrary->setVisible(offersLibrary());
}

void ImageViewer::updateMarks()
{
    const bool any = !m_items.isEmpty();
    const Item empty;
    const Item &item = any ? m_items.at(m_index) : empty;
    m_bestMark->setVisible(any && item.bestShot);
    m_rejectMark->setVisible(any && item.rejected);
    m_inatMark->setVisible(any && item.onInat);
}

bool ImageViewer::offersLocation() const
{
    return !m_items.isEmpty() && !m_items.at(m_index).hasGps
           && isSignalConnected(QMetaMethod::fromSignal(&ImageViewer::setLocationRequested));
}

bool ImageViewer::offersLibrary() const
{
    return !m_items.isEmpty() && m_items.at(m_index).captureId > 0
           && isSignalConnected(QMetaMethod::fromSignal(&ImageViewer::showInLibraryRequested));
}

void ImageViewer::openMap()
{
    if (m_items.isEmpty())
        return;
    const Item &item = m_items.at(m_index);
    if (!item.hasGps) {
        requestLocation();
        return;
    }
    QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.openstreetmap.org/?mlat=%1&mlon=%2#map=16/%1/%2")
                                       .arg(item.latitude, 0, 'f', 6)
                                       .arg(item.longitude, 0, 'f', 6)));
}

void ImageViewer::requestLocation()
{
    if (offersLocation())
        emit setLocationRequested(m_index);
}

void ImageViewer::copyImage()
{
    if (!m_current.isNull())
        QGuiApplication::clipboard()->setImage(m_current);
}

void ImageViewer::loadExif(const QString &path)
{
    if (path.isEmpty() || m_exif.contains(path))
        return;
    m_exif.insert(path, nullptr);   // asked for
    auto *watcher = new QFutureWatcher<scan::ExifData>(this);
    connect(watcher, &QFutureWatcher<scan::ExifData>::finished, this, [this, watcher, path] {
        m_exif.insert(path, std::make_shared<scan::ExifData>(watcher->result()));
        watcher->deleteLater();
        if (!m_items.isEmpty() && m_items.at(m_index).path == path)
            updatePanel();
    });
    watcher->setFuture(QtConcurrent::run([path] { return scan::readPhotoExif(path); }));
}

void ImageViewer::updatePanel()
{
    if (m_items.isEmpty()) {
        m_panel->showEmpty(tr("No photo"));
        return;
    }
    const Item &item = m_items.at(m_index);
    const QFileInfo file(item.path);
    const std::shared_ptr<scan::ExifData> exif = m_exif.value(item.path);

    // Its name, or the viewer's title for it; the common name (or the
    // owner's caption) under it.
    // Both names of its taxon, in the order View > Display… sets; the
    // scientific one in italics.
    const names::Ordered taxon = names::ordered(item.species, item.commonName);
    const bool named = !item.species.isEmpty();
    const QString title = named ? taxon.first : windowTitle();
    QString subtitle;
    if (named && !taxon.second.isEmpty())
        subtitle = taxon.firstIsScientific ? taxon.second.toHtmlEscaped()
                                           : QStringLiteral("<i>%1</i>").arg(taxon.second.toHtmlEscaped());
    else if (!named && !item.commonName.isEmpty() && item.commonName != title)
        subtitle = item.commonName.toHtmlEscaped();
    else if (item.species.isEmpty() && !item.caption.isEmpty() && item.caption != item.title)
        subtitle = item.caption.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    QList<PhotoPanel::Badge> badges;
    if (item.bestShot)
        badges.append({PhotoPanel::Tone::Gold, tr("Best shot")});
    if (item.rejected)
        badges.append({PhotoPanel::Tone::Error, tr("Rejected")});
    if (item.onInat)
        badges.append({PhotoPanel::Tone::Ok, tr("On iNaturalist")});
    m_panel->setHeader(title, subtitle, badges);
    m_panel->setTitleItalic(named && taxon.firstIsScientific);

    const QString none = PhotoPanel::muted(tr("Not known"));
    QList<PhotoPanel::Row> rows;
    // Taken: the moment from the file when it has one, else the day known.
    QString taken;
    if (exif && exif->dateTimeOriginal.isValid())
        taken = QLocale().toString(exif->dateTimeOriginal.date(), QLocale::LongFormat) + QStringLiteral(", ")
                + QLocale().toString(exif->dateTimeOriginal.time(), QLocale::ShortFormat);
    else if (item.taken.isValid())
        taken = QLocale().toString(item.taken, QLocale::LongFormat);
    rows.append({tr("Taken"), taken.isEmpty() ? none : taken.toHtmlEscaped(), {}});
    rows.append({tr("Where"),
                 item.hasGps ? QStringLiteral("%1, %2").arg(item.latitude, 0, 'f', 5).arg(item.longitude, 0, 'f', 5)
                             : PhotoPanel::muted(offersLocation() ? tr("None — Set Location… (L)") : tr("None")),
                 {}});
    if (!item.credit.isEmpty())
        rows.append({tr("Photo"), item.credit.toHtmlEscaped(), {}});
    const QString folder = !item.showFile ? QString() : item.folder.isEmpty() ? file.absolutePath() : item.folder;
    if (!folder.isEmpty()) {
        // The last two folders; the whole path in the tooltip.
        const QStringList parts = QDir::toNativeSeparators(folder).split(QDir::separator(), Qt::SkipEmptyParts);
        const QString shortFolder = parts.size() > 2 ? QStringLiteral("…") + QDir::separator()
                                                           + parts.mid(parts.size() - 2).join(QDir::separator())
                                                     : QDir::toNativeSeparators(folder);
        rows.append({tr("Folder"), shortFolder.toHtmlEscaped(), QDir::toNativeSeparators(folder)});
    }
    if (!item.path.isEmpty() && item.showFile) {
        QStringList fileParts{file.fileName().toHtmlEscaped()};
        QStringList sizes;
        if (!m_current.isNull())
            sizes << QStringLiteral("%1 × %2").arg(m_current.width()).arg(m_current.height());
        if (file.exists())
            sizes << QLocale().formattedDataSize(file.size(), 1);
        if (!sizes.isEmpty())
            fileParts << PhotoPanel::muted(sizes.join(QStringLiteral(" · ")));
        rows.append({tr("File"), fileParts.join(QStringLiteral("<br>")), QDir::toNativeSeparators(item.path)});
    }
    if (exif) {
        QStringList camera;
        if (const QString name = scan::prettyCameraName(exif->cameraMake, exif->cameraModel); !name.isEmpty())
            camera << name.toHtmlEscaped();
        if (!exif->lensModel.isEmpty())
            camera << PhotoPanel::muted(exif->lensModel);
        if (!camera.isEmpty())
            rows.append({tr("Camera"), camera.join(QStringLiteral("<br>")), {}});
        QStringList exposure;
        if (exif->exposureTime)
            exposure << scan::exposureText(*exif->exposureTime);
        if (exif->fNumber)
            exposure << scan::apertureText(*exif->fNumber);
        if (exif->iso)
            exposure << tr("ISO %1").arg(*exif->iso);
        if (exif->focalLength)
            exposure << scan::focalText(*exif->focalLength);
        exposure.removeAll(QString());
        if (!exposure.isEmpty())
            rows.append({tr("Exposure"), exposure.join(QStringLiteral(" · ")).toHtmlEscaped(), {}});
    }
    m_panel->setRows(rows);
}

void ImageViewer::updateIdentifyButton()
{
    m_identifyButton->setVisible(m_identify && !m_items.isEmpty() && m_items.at(m_index).canIdentify);
    m_identifyButton->setEnabled(!m_current.isNull());
}

void ImageViewer::applyTone()
{
    const ThemeColors &c = ThemeManager::instance().colors();
    m_image->setTone(c.viewerCanvas, c.viewerText);
    // Round a photo smaller than the window, the same colour.
    QPalette pal = m_scroll->viewport()->palette();
    pal.setColor(QPalette::Window, c.viewerCanvas);
    m_scroll->viewport()->setPalette(pal);
    m_scroll->viewport()->setAutoFillBackground(true);
}

void ImageViewer::updateRejectButton()
{
    if (m_items.isEmpty() || !m_items.at(m_index).canReject) {
        m_reject->hide();
        return;
    }
    const bool rejected = m_items.at(m_index).rejected;
    m_reject->setChecked(rejected);
    m_reject->setText(rejected ? tr("Rejected — Keep") : tr("Reject"));
    m_reject->setToolTip(rejected ? tr("It's rejected: keep it after all (R)") : tr("Reject it, and go on to the next (R)"));
    m_reject->show();
}

void ImageViewer::updateNameButton()
{
    m_name->setVisible(!m_items.isEmpty() && m_items.at(m_index).canName);
}

void ImageViewer::toggleReject()
{
    if (m_items.isEmpty() || !m_items.at(m_index).canReject)
        return;
    const int index = m_index;
    const bool reject = !m_items.at(index).rejected;
    emit rejectToggleRequested(index, reject);
    // On to the next photo, as when culling; taking one back stays on it.
    if (reject && m_items.at(index).rejected && index == m_index)
        step(1);
}

void ImageViewer::updateItem(int index, const Item &item)
{
    if (index < 0 || index >= m_items.size())
        return;
    const bool samePhoto = m_items.at(index).path == item.path;
    m_items[index] = item;
    if (index != m_index)
        return;
    if (!samePhoto) {
        showCurrent();
        return;
    }
    setWindowTitle(item.title.isEmpty() ? tr("Photo") : item.title);
    m_title->setText(windowTitle());
    m_title->setToolTip(item.caption);
    m_filmstrip->updateEntry(index, {item.path, item.hash, item.rejected, item.bestShot});
    updateActions();
    updatePanel();
}

void ImageViewer::updateMapButton()
{
    if (m_items.isEmpty()) {
        m_viewOnMap->hide();
        m_setLocation->hide();
        return;
    }
    m_viewOnMap->setVisible(m_items.at(m_index).hasGps);
    m_setLocation->setVisible(offersLocation());
}

void ImageViewer::updateBestShotButton()
{
    if (m_items.isEmpty()) {
        m_bestShot->hide();
        return;
    }
    const Item &item = m_items.at(m_index);
    m_bestShot->setVisible(item.captureId > 0
                           && isSignalConnected(QMetaMethod::fromSignal(&ImageViewer::bestShotToggleRequested)));
    m_bestShot->setEnabled(item.canBestShot);
    m_bestShot->setChecked(item.bestShot);
    m_bestShot->setText(item.bestShot ? tr("Best Shot") : tr("Best Shot"));
    m_bestShot->setToolTip(!item.canBestShot ? tr("Give it a species first, then it can be a best shot")
                           : item.bestShot   ? tr("One of your best shots: take it out (B)")
                                             : tr("Add it to your best shots (B)"));
}

void ImageViewer::markBestShot(qint64 captureId, bool on)
{
    if (captureId <= 0)
        return;
    for (int i = 0; i < m_items.size(); ++i) {
        Item &item = m_items[i];
        if (item.captureId != captureId)
            continue;
        item.bestShot = on;
        m_filmstrip->updateEntry(i, {item.path, item.hash, item.rejected, item.bestShot});
    }
    updateBestShotButton();
    updateMarks();
    updatePanel();
}

void ImageViewer::updateCounter()
{
    if (m_items.isEmpty())
        return;
    m_counter->setText(m_items.size() > 1 ? tr("%1 of %2").arg(m_index + 1).arg(m_items.size()) : QString());
    m_zoom->setVisible(!m_current.isNull());
    m_zoom->setText(m_fit ? tr("Fit") : tr("%1%").arg(std::lround(m_scale * 100)));
}

double ImageViewer::fitScale() const
{
    if (m_current.isNull())
        return 1.0;
    const QSizeF vp = QSizeF(m_scroll->viewport()->size()) * devicePixelRatioF();
    // Never blown up past actual pixels just to fill the window.
    return std::min({1.0, vp.width() / m_current.width(), vp.height() / m_current.height()});
}

QPoint ImageViewer::viewportCenter() const
{
    return m_scroll->viewport()->rect().center();
}

// Draws the image at the current zoom, then scrolls so m_spot is in the
// middle of the view.
void ImageViewer::rescale()
{
    if (m_current.isNull())
        return;
    const double scale = m_fit ? fitScale() : m_scale;
    m_image->setScale(scale);
    const QSize logical = m_image->logicalImageSize();
    m_image->resize(logical.expandedTo(m_scroll->viewport()->size()));

    // Centre on the spot.
    const QSize vp = m_scroll->viewport()->size();
    const QPoint offset = m_image->imageOffset();
    m_scroll->horizontalScrollBar()->setValue(
        int(offset.x() + m_spot.x() * logical.width() - vp.width() / 2.0));
    m_scroll->verticalScrollBar()->setValue(
        int(offset.y() + m_spot.y() * logical.height() - vp.height() / 2.0));
    m_scroll->viewport()->setCursor(m_image->width() > vp.width() || m_image->height() > vp.height()
                                        ? Qt::OpenHandCursor
                                        : Qt::ArrowCursor);
    updateCounter();
    placeOverlays();
    updateNavigator();
}

void ImageViewer::placeOverlays()
{
    const QRect vp = m_scroll->viewport()->geometry();
    const int y = vp.top() + (vp.height() - m_prevEdge->height()) / 2;
    m_prevEdge->move(vp.left() + 8, y);
    m_nextEdge->move(vp.right() - 8 - m_nextEdge->width(), y);
    m_navigator->move(vp.left() + 12, vp.bottom() - 12 - m_navigator->height());
}

void ImageViewer::showEdges()
{
    if (m_items.size() < 2)
        return;
    m_prevEdge->setVisible(m_index > 0);
    m_nextEdge->setVisible(m_index + 1 < m_items.size());
    m_prevEdge->raise();
    m_nextEdge->raise();
    m_edgeTimer->start();
}

void ImageViewer::updateNavigator()
{
    const QSize logical = m_image->logicalImageSize();
    const QSize vp = m_scroll->viewport()->size();
    const bool zoomedIn = !m_current.isNull() && !logical.isEmpty()
                          && (logical.width() > vp.width() + 1 || logical.height() > vp.height() + 1);
    // Not when there's hardly room for it.
    const bool show = zoomedIn && vp.width() > m_navigator->width() * 3 && vp.height() > m_navigator->height() * 2;
    m_navigator->setVisible(show);
    if (!show)
        return;
    const QPoint offset = m_image->imageOffset();
    const QRectF part((m_scroll->horizontalScrollBar()->value() - offset.x()) / double(logical.width()),
                      (m_scroll->verticalScrollBar()->value() - offset.y()) / double(logical.height()),
                      vp.width() / double(logical.width()), vp.height() / double(logical.height()));
    m_navigator->setVisiblePart(part);
    m_navigator->raise();
}

void ImageViewer::zoomTo(double scale, QPoint anchor)
{
    if (m_current.isNull())
        return;
    clearSelection();   // it would no longer be round the same part
    // The image point under the anchor, as a fraction of the image.
    const QSize logical = m_image->logicalImageSize();
    if (!logical.isEmpty()) {
        const QPoint offset = m_image->imageOffset();
        const QPointF at(m_scroll->horizontalScrollBar()->value() + anchor.x() - offset.x(),
                         m_scroll->verticalScrollBar()->value() + anchor.y() - offset.y());
        const QPointF frac(std::clamp(at.x() / logical.width(), 0.0, 1.0),
                           std::clamp(at.y() / logical.height(), 0.0, 1.0));
        // Then the view is moved so that point stays under the anchor.
        const double newScale = scale <= 0 ? fitScale() : scale;
        const QSizeF newLogical = QSizeF(m_current.size()) * newScale / devicePixelRatioF();
        const QPointF vpCenter = QPointF(m_scroll->viewport()->size().width(), m_scroll->viewport()->size().height()) / 2.0;
        m_spot = QPointF(std::clamp(frac.x() + (vpCenter.x() - anchor.x()) / newLogical.width(), 0.0, 1.0),
                         std::clamp(frac.y() + (vpCenter.y() - anchor.y()) / newLogical.height(), 0.0, 1.0));
    }
    m_fit = scale <= 0;
    if (!m_fit)
        m_scale = std::clamp(scale, 0.05, 16.0);
    rescale();
}

void ImageViewer::zoomBy(double factor, QPoint anchor)
{
    const double from = m_fit ? fitScale() : m_scale;
    double to = from * factor;
    // Stop at actual pixels on the way through, and at fit on the way out.
    if ((from < 1.0 && to > 1.0) || (from > 1.0 && to < 1.0))
        to = 1.0;
    if (to <= fitScale() && factor < 1.0) {
        zoomTo(0, anchor);
        return;
    }
    zoomTo(to, anchor);
}

void ImageViewer::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    clearSelection();
    rescale();
}

bool ImageViewer::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_scroll->viewport())
        return QDialog::eventFilter(watched, event);
    switch (event->type()) {
    case QEvent::Wheel: {
        auto *wheel = static_cast<QWheelEvent *>(event);
        const int delta = wheel->angleDelta().y();
        if (delta != 0)
            zoomBy(std::pow(1.25, delta / 120.0), wheel->position().toPoint());
        return true;
    }
    case QEvent::MouseButtonDblClick: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        zoomTo(m_fit ? 1.0 : 0.0, mouse->position().toPoint());
        return true;
    }
    case QEvent::MouseButtonPress: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton && (mouse->modifiers() & Qt::ShiftModifier)
            && !m_items.isEmpty() && m_items.at(m_index).canIdentify && !m_current.isNull()) {
            // Shift+drag: a part to identify on its own.
            m_selecting = true;
            m_selection.reset();
            m_selectFrom = mouse->position().toPoint();
            m_band->setGeometry(QRect(m_selectFrom, QSize()));
            m_band->show();
            return true;
        }
        if (mouse->button() == Qt::LeftButton) {
            clearSelection();
            m_panning = true;
            m_panFrom = mouse->position().toPoint();
            if (m_scroll->viewport()->cursor().shape() == Qt::OpenHandCursor)
                m_scroll->viewport()->setCursor(Qt::ClosedHandCursor);
            return true;
        }
        break;
    }
    case QEvent::Enter:
        showEdges();
        break;
    case QEvent::MouseMove: {
        if (!m_panning && !m_selecting)
            showEdges();
        if (m_selecting) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            m_band->setGeometry(QRect(m_selectFrom, mouse->position().toPoint()).normalized());
            return true;
        }
        if (!m_panning)
            break;
        auto *mouse = static_cast<QMouseEvent *>(event);
        const QPoint d = mouse->position().toPoint() - m_panFrom;
        m_panFrom = mouse->position().toPoint();
        m_scroll->horizontalScrollBar()->setValue(m_scroll->horizontalScrollBar()->value() - d.x());
        m_scroll->verticalScrollBar()->setValue(m_scroll->verticalScrollBar()->value() - d.y());
        return true;
    }
    case QEvent::MouseButtonRelease: {
        if (m_selecting) {
            m_selecting = false;
            const QRect band = m_band->geometry();
            const QRectF part = toPicture(band);
            if (band.width() < 8 || band.height() < 8 || part.isEmpty())
                clearSelection();   // a click, not a box
            else
                m_selection = part;
            return true;
        }
        if (!m_panning)
            break;
        m_panning = false;
        if (m_scroll->viewport()->cursor().shape() == Qt::ClosedHandCursor)
            m_scroll->viewport()->setCursor(Qt::OpenHandCursor);
        // Remember the spot, so the next photo opens there too.
        const QSize logical = m_image->logicalImageSize();
        if (!logical.isEmpty()) {
            const QSize vp = m_scroll->viewport()->size();
            const QPoint offset = m_image->imageOffset();
            m_spot = QPointF(std::clamp((m_scroll->horizontalScrollBar()->value() + vp.width() / 2.0 - offset.x())
                                            / logical.width(), 0.0, 1.0),
                             std::clamp((m_scroll->verticalScrollBar()->value() + vp.height() / 2.0 - offset.y())
                                            / logical.height(), 0.0, 1.0));
        }
        return true;
    }
    default:
        break;
    }
    return QDialog::eventFilter(watched, event);
}

QList<KeyHint> ImageViewer::keys()
{
    return {
        {tr("← or →"), tr("The previous or next photo (↑, ↓, PgUp, PgDn too).")},
        {QStringLiteral("Space"), tr("The next photo.")},
        {tr("Home, End"), tr("The first or last photo.")},
        {QStringLiteral("A"), tr("Actual pixels at the pointer, or back to fit.")},
        {QStringLiteral("+ or −"), tr("Zoom in or out (the wheel too).")},
        {tr("0 or F"), tr("Fit the photo to the window.")},
        {QStringLiteral("R"), tr("Reject it, or keep it again.")},
        {QStringLiteral("N"), tr("Name it (in Organise).")},
        {QStringLiteral("I"), tr("Identify it with iNaturalist.")},
        {QStringLiteral("B"), tr("A best shot, or not (a photo with a species).")},
        {QStringLiteral("L"), tr("See where it was taken; Set Location… when it has no location.")},
        {QStringLiteral("O"), tr("Show the file in its folder.")},
        {QStringLiteral("P"), tr("Show or hide the details panel.")},
        {QStringLiteral("T"), tr("Show or hide the strip of thumbnails.")},
        {QStringLiteral("Ctrl+C"), tr("Copy the photo.")},
        {QStringLiteral("F11"), tr("Full screen, or back.")},
        {QStringLiteral("Esc"), tr("Close the suggestions, clear the selection box, then close.")},
    };
}

void ImageViewer::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Left:
    case Qt::Key_Up:
    case Qt::Key_PageUp:
        step(-1);
        break;
    case Qt::Key_Right:
    case Qt::Key_Down:
    case Qt::Key_PageDown:
    case Qt::Key_Space:
        step(1);
        break;
    case Qt::Key_Home:
        m_index = 0;
        showCurrent();
        break;
    case Qt::Key_End:
        m_index = qMax(0, m_items.size() - 1);
        showCurrent();
        break;
    case Qt::Key_A: {
        // Actual pixels at the spot under the pointer (or the middle), or back to fit.
        QPoint at = m_scroll->viewport()->mapFromGlobal(QCursor::pos());
        if (!m_scroll->viewport()->rect().contains(at))
            at = viewportCenter();
        zoomTo(m_fit || std::abs(m_scale - 1.0) > 1e-6 ? 1.0 : 0.0, at);
        break;
    }
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        zoomBy(1.25, viewportCenter());
        break;
    case Qt::Key_Minus:
        zoomBy(0.8, viewportCenter());
        break;
    case Qt::Key_0:
    case Qt::Key_F:
        m_spot = QPointF(0.5, 0.5);
        zoomTo(0, viewportCenter());
        break;
    case Qt::Key_R:
        if (!m_items.isEmpty() && m_items.at(m_index).canReject)
            toggleReject();
        else
            QDialog::keyPressEvent(event);
        break;
    case Qt::Key_N:
        if (!m_items.isEmpty() && m_items.at(m_index).canName)
            emit nameRequested(m_index);
        else
            QDialog::keyPressEvent(event);
        break;
    case Qt::Key_I:
        identify();
        break;
    case Qt::Key_B:
        if (m_bestShot->isVisibleTo(this) && m_bestShot->isEnabled())
            m_bestShot->click();
        break;
    case Qt::Key_L:
        if (!m_items.isEmpty() && m_items.at(m_index).hasGps)
            openMap();
        else
            requestLocation();
        break;
    case Qt::Key_O:
        if (m_openFolder->isVisibleTo(this) && !m_items.isEmpty() && m_items.at(m_index).showFile)
            m_openFolder->click();
        break;
    case Qt::Key_P:
        m_panelButton->click();
        break;
    case Qt::Key_T:
        if (m_filmstripButton->isVisibleTo(this))
            m_filmstripButton->click();
        break;
    case Qt::Key_F11:
        toggleViewerFullScreen(this, m_windowed);
        break;
    case Qt::Key_Escape:
        // First the suggestions, then the box, then the viewer.
        if (m_identify && m_identify->isVisible())
            closeIdentify();
        else if (m_selection || m_selecting)
            clearSelection();
        else
            QDialog::keyPressEvent(event);
        break;
    default:
        QDialog::keyPressEvent(event);
    }
}

} // namespace pl
