#include "ui/OrganiseView.h"


#include "app/Application.h"
#include "db/Database.h"
#include "geo/LocalityStore.h"
#include "match/CandidateFinder.h"
#include "net/GeocodeClient.h"
#include "organise/OrganiseMover.h"
#include "settings/Settings.h"
#include "thumb/ThumbnailCache.h"
#include "ui/ImageViewer.h"
#include "ui/OrganiseInspector.h"
#include "ui/OrganiseStepper.h"
#include "scan/FileScanner.h"
#include "organise/Sharpness.h"
#include "ui/AnnotationsDialog.h"
#include "ui/CardImportDialog.h"
#include "ui/CardImportJob.h"
#include "scan/LibraryWatcher.h"
#include "ui/CompareViewer.h"
#include "ui/GeotagDialog.h"
#include "ui/IdentifyPanel.h"
#include "ui/IdentifyRunsDialog.h"
#include "ui/Theme.h"

#include <QAbstractListModel>
#include <QApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDirIterator>
#include <QFileInfo>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QMenu>
#include <QMetaMethod>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPlainTextEdit>
#include <QCheckBox>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QPromise>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QTimer>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QUrl>
#include <QFont>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtConcurrent>

namespace pl {

namespace ui_organise {

// A stage page's line: one line, shortened with "…" when the row is narrow
// (all of it in its tooltip), so the row never grows taller.
class NoteLabel : public QLabel
{
public:
    explicit NoteLabel(QWidget *parent) : QLabel(parent) {}
    void setNote(const QString &text, const QString &more = {})
    {
        setText(text);
        setToolTip(more.isEmpty() ? text : text + QStringLiteral("\n\n") + more);
        updateGeometry();
    }
    QSize minimumSizeHint() const override { return {60, QLabel::minimumSizeHint().height()}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setPen(palette().color(foregroundRole()));
        const QRect r = contentsRect();
        p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter, fontMetrics().elidedText(text(), Qt::ElideRight, r.width()));
    }
};

constexpr int kThumbPx = 512;   // sharp enough for the largest filmstrip frames

enum Role {
    KindsRole = Qt::UserRole + 1,
    TakenRole,
    RunNameRole,
    RunStartRole,
    RunNumberRole,
    RejectedRole,
    NamingEndRole,
    HasGpsRole,
    BestRole,
    PlaceRole,      // the place's name; empty without GPS or while places are off
    PlaceStateRole, // a PlaceState
    BurstRole,      // a BurstPosition
    SharpestRole,   // the sharpest of its burst
    UnsureRole,     // its name is marked not sure
};

enum BurstPosition { NotInBurst, BurstFirst, BurstMiddle, BurstLast };

enum PlaceState { NoPlace, PlaceFinding, PlaceKnown, PlaceUnavailable };

// Photos within ~100 m share a place: the same rounding as the catalogue's
// geocode_cache.
QString placeKey(double lat, double lon)
{
    return QString::asprintf("%.3f,%.3f", lat, lon);
}

QString placeKey(const organise::Item &item)
{
    return item.hasGps() ? placeKey(*item.latitude, *item.longitude) : QString();
}

// "Town, State, Country" without the country, for a thumbnail.
QString shortPlace(const QString &place)
{
    QStringList parts = place.split(QStringLiteral(", "));
    if (parts.size() >= 3)
        parts.removeLast();
    return parts.join(QStringLiteral(", "));
}

// The session's shots, with their thumbnails.
class OrganiseModel : public QAbstractListModel
{
public:
    OrganiseModel(organise::OrganiseSession &session, thumb::ThumbnailCache &thumbs, QObject *parent)
        : QAbstractListModel(parent), m_session(session), m_thumbs(thumbs)
    {
        QObject::connect(&m_thumbs, &thumb::ThumbnailCache::ready, this,
                         [this](const QString &key, int px) {
                             if (px != kThumbPx)
                                 return;
                             if (const auto it = m_rowByKey.constFind(key); it != m_rowByKey.constEnd())
                                 emit dataChanged(index(*it), index(*it), {Qt::DecorationRole});
                         });
    }

    void reset()
    {
        beginResetModel();
        m_rowByKey.clear();
        for (int i = 0; i < m_session.count(); ++i)
            m_rowByKey.insert(thumb::ThumbnailCache::keyFor({}, m_session.items().at(i).previewPath), i);
        endResetModel();
    }

    // Rows from..to have been added at the end, by `apply`.
    void appendRows(int from, int to, const std::function<void()> &apply)
    {
        beginInsertRows({}, from, to);
        apply();
        for (int i = from; i <= to && i < m_session.count(); ++i)
            m_rowByKey.insert(thumb::ThumbnailCache::keyFor({}, m_session.items().at(i).previewPath), i);
        endInsertRows();
    }

    // Places: looked up by coordinate, kept for the session (they don't
    // depend on the folder).
    bool showPlaces = false;
    QHash<QString, QString> places;   // placeKey -> "Town, State, Country" ("" = none there)
    QSet<QString> unavailable;        // lookups that failed this session
    // Bursts: each photo's place in one, and the sharpest of each.
    QHash<int, int> burstPosition;    // row -> BurstPosition
    QSet<int> sharpest;

    PlaceState placeState(const organise::Item &item) const
    {
        if (!item.hasGps())
            return NoPlace;
        const QString key = placeKey(item);
        if (places.contains(key))
            return places.value(key).isEmpty() ? NoPlace : PlaceKnown;
        return unavailable.contains(key) ? PlaceUnavailable : PlaceFinding;
    }

    // Every photo at `key` has its place now.
    void placeChanged(const QString &key)
    {
        for (int i = 0; i < m_session.count(); ++i) {
            if (placeKey(m_session.items().at(i)) == key)
                emit dataChanged(index(i), index(i), {PlaceRole, PlaceStateRole, Qt::ToolTipRole});
        }
    }

    void allChanged()
    {
        if (m_session.count() > 0)
            emit dataChanged(index(0), index(m_session.count() - 1));
    }

    // Everything from `row` on may have changed run.
    void runChanged(int row)
    {
        if (m_session.count() > 0)
            emit dataChanged(index(std::max(0, row)), index(m_session.count() - 1));
    }

    int rowCount(const QModelIndex &parent = {}) const override
    {
        return parent.isValid() ? 0 : m_session.count();
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid() || index.row() >= m_session.count())
            return {};
        const int row = index.row();
        const organise::Item &item = m_session.items().at(row);
        switch (role) {
        case Qt::DisplayRole:
            return item.baseName;
        case Qt::DecorationRole:
            return m_thumbs.thumbnail({}, item.previewPath, kThumbPx);
        case Qt::ToolTipRole: {
            QString tip = QStringList(item.files)
                              .replaceInStrings(QRegularExpression(QStringLiteral(".*/")), QString())
                              .join(QLatin1Char('\n'));
            if (item.hasGps()) {
                tip += QStringLiteral("\n") + QObject::tr("Taken at %1, %2")
                                                  .arg(*item.latitude, 0, 'f', 5)
                                                  .arg(*item.longitude, 0, 'f', 5);
                const QString place = places.value(placeKey(item));
                if (!place.isEmpty())
                    tip += QStringLiteral("\n") + place;
            }
            return tip;
        }
        case KindsRole:
            return item.kinds.join(QLatin1Char('+'));
        case TakenRole:
            return item.taken;
        case RunNameRole:
            return m_session.runName(row);
        case RunStartRole:
            return !m_session.nameAt(row).isEmpty();
        case RunNumberRole:
            return m_session.runNumber(row);
        case RejectedRole:
            return m_session.isRejected(row);
        case NamingEndRole:
            return m_session.isNamingEndAt(row);
        case HasGpsRole:
            return item.hasGps();
        case BestRole:
            return m_session.isBest(row);
        case PlaceRole:
            return showPlaces ? places.value(placeKey(item)) : QString();
        case PlaceStateRole:
            return showPlaces ? placeState(item) : NoPlace;
        case BurstRole:
            return burstPosition.value(row, NotInBurst);
        case SharpestRole:
            return sharpest.contains(row);
        case UnsureRole:
            return m_session.isUnsure(row);
        default:
            return {};
        }
    }

private:
    organise::OrganiseSession &m_session;
    thumb::ThumbnailCache &m_thumbs;
    QHash<QString, int> m_rowByKey;
};

// A five-pointed star filling `box`.
QPolygonF starIn(const QRectF &box)
{
    constexpr double kPi = 3.14159265358979323846;
    const QPointF c = box.center();
    const qreal outer = std::min(box.width(), box.height()) / 2.0;
    const qreal inner = outer * 0.42;
    QPolygonF star;
    for (int i = 0; i < 10; ++i) {
        const qreal r = i % 2 == 0 ? outer : inner;
        const qreal a = -kPi / 2.0 + i * kPi / 5.0;
        star << QPointF(c.x() + r * std::cos(a), c.y() + r * std::sin(a));
    }
    return star;
}

// A framed photo: its run's band and name on top, the picture, then the file
// name and when it was taken; rejects crossed out.
class OrganiseDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize cell{260, 240};
    static constexpr int kBand = 24;
    static constexpr int kCaptionLine = 18;
    static constexpr int kMargin = 5;
    bool showPlaces = false;   // a third caption line, for the place

    // Name and kinds, the date, and the place when it's shown.
    int captionHeight() const { return 2 + kCaptionLine * (showPlaces ? 3 : 2); }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return cell; }

    static QRect frameRect(const QRect &cellRect) { return cellRect.adjusted(kMargin, kMargin, -kMargin, -kMargin); }
    QRect imageRect(const QRect &cellRect) const
    {
        const QRect f = frameRect(cellRect);
        return QRect(f.left() + 6, f.top() + kBand + 4, f.width() - 12, f.height() - kBand - captionHeight() - 8);
    }
    // The corner button that opens the photo full size.
    QRect zoomRect(const QRect &cellRect) const
    {
        const QRect img = imageRect(cellRect);
        return QRect(img.right() - 26, img.bottom() - 26, 24, 24);
    }

    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const ThemeColors &t = themeColors(currentThemeVariant());
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QRect frame = frameRect(option.rect);
        const bool selected = option.state & QStyle::State_Selected;

        p->setPen(QPen(selected ? t.primaryAccent : t.border, selected ? 3 : 1));
        p->setBrush(t.panel);
        p->drawRoundedRect(frame, t.radius, t.radius);

        // The run: its colour alternates so neighbouring runs stand apart.
        const QString run = index.data(RunNameRole).toString()
                            + (index.data(UnsureRole).toBool() ? QObject::tr("  (not sure)") : QString());
        const int runNumber = index.data(RunNumberRole).toInt();
        if (!run.isEmpty()) {
            const QColor colour = runNumber % 2 == 0 ? t.primaryAccent : t.secondaryAccent;
            QRect band(frame.left() + 1, frame.top() + 1, frame.width() - 2, kBand);
            if (index.data(RunStartRole).toBool()) {
                QPainterPath path;
                path.addRoundedRect(band, t.radius, t.radius);
                p->fillPath(path, colour);
                QFont f = option.font;
                f.setBold(true);
                p->setFont(f);
                p->setPen(Qt::white);
                p->drawText(band.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft,
                            QFontMetrics(f).elidedText(run, Qt::ElideRight, band.width() - 16));
            } else {
                band.setHeight(6);
                QColor faint = colour;
                faint.setAlpha(150);
                p->fillRect(band.adjusted(t.radius, 0, -t.radius, 0), faint);
                p->setFont(option.font);
                p->setPen(t.mutedText);
                p->drawText(QRect(frame.left() + 8, frame.top() + 7, frame.width() - 16, kBand - 6),
                            Qt::AlignVCenter | Qt::AlignLeft,
                            QFontMetrics(option.font).elidedText(run, Qt::ElideRight, frame.width() - 16));
            }
        }

        // The picture.
        const QRect img = imageRect(option.rect);
        const QPixmap px = index.data(Qt::DecorationRole).value<QPixmap>();
        if (!px.isNull()) {
            const QSize scaled = px.size().scaled(img.size(), Qt::KeepAspectRatio);
            const QRect target(img.center().x() - scaled.width() / 2, img.center().y() - scaled.height() / 2,
                               scaled.width(), scaled.height());
            p->drawPixmap(target, px);
            if (index.data(HasGpsRole).toBool())
                drawGeoPill(p, t, target, option.font);
            if (index.data(SharpestRole).toBool())
                drawPill(p, t, QPoint(target.left() + 5, target.top() + 5), option.font, QObject::tr("SHARPEST"));
            // A best shot: a gold star at the top right.
            if (index.data(BestRole).toBool()) {
                p->setPen(QPen(QColor(0, 0, 0, 120), 1.2));
                p->setBrush(t.bestShotGold);
                p->drawPolygon(starIn(QRectF(target.right() - 30, target.top() + 6, 24, 24)));
            }
        } else {
            p->setPen(t.mutedText);
            p->drawText(img, Qt::AlignCenter, QObject::tr("Loading…"));
        }

        const bool rejected = index.data(RejectedRole).toBool();
        if (rejected) {
            p->fillRect(img, QColor(0, 0, 0, 140));
            p->setPen(QPen(t.statusUnmatched, 6, Qt::SolidLine, Qt::RoundCap));
            const int s = std::min(img.width(), img.height()) / 4;
            const QPoint c = img.center();
            p->drawLine(c + QPoint(-s, -s), c + QPoint(s, s));
            p->drawLine(c + QPoint(-s, s), c + QPoint(s, -s));
        }

        // A burst: a bar along the foot of each of its photos, joined up
        // between them (rounded at its ends).
        if (const int burst = index.data(BurstRole).toInt(); burst != NotInBurst) {
            const int left = burst == BurstFirst ? frame.left() + 10 : option.rect.left();
            const int right = burst == BurstLast ? frame.right() - 10 : option.rect.right();
            QColor bar = t.secondaryAccent;
            bar.setAlpha(200);
            p->setPen(Qt::NoPen);
            p->setBrush(bar);
            p->drawRoundedRect(QRect(left, option.rect.bottom() - 3, right - left, 4), 2, 2);
        }

        // Full-size button.
        const QRect zoom = zoomRect(option.rect);
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(0, 0, 0, 120));
        p->drawEllipse(zoom);
        p->setPen(Qt::white);
        p->drawText(zoom, Qt::AlignCenter, QStringLiteral("⤢"));

        // File name and kinds, then the date taken.
        QFont small = option.font;
        p->setFont(small);
        p->setPen(rejected ? t.mutedText : t.text);
        const QRect caption(frame.left() + 8, img.bottom() + 4, frame.width() - 16, captionHeight());
        const QString line1 = index.data(Qt::DisplayRole).toString() + QStringLiteral("  ·  ")
                              + index.data(KindsRole).toString()
                              + (rejected ? QObject::tr("  ·  reject") : QString())
                              + (index.data(BestRole).toBool() ? QObject::tr("  ·  ★ best shot") : QString())
                              + (index.data(NamingEndRole).toBool()
                                     ? QObject::tr("  ·  last of its taxon")
                                     : QString());
        const QDateTime taken = index.data(TakenRole).toDateTime();
        const QString line2 = QLocale().toString(taken, QLocale::ShortFormat);
        const QFontMetrics fm(small);
        p->drawText(caption.left(), caption.top() + fm.ascent(), fm.elidedText(line1, Qt::ElideRight, caption.width()));
        p->setPen(t.mutedText);
        p->drawText(caption.left(), caption.top() + fm.height() + fm.ascent(),
                    fm.elidedText(line2, Qt::ElideRight, caption.width()));
        if (showPlaces) {
            QString line3;
            switch (index.data(PlaceStateRole).toInt()) {
            case PlaceKnown:
                line3 = shortPlace(index.data(PlaceRole).toString());
                p->setPen(rejected ? t.mutedText : t.text);
                break;
            case PlaceFinding:
                line3 = QObject::tr("Finding place…");
                break;
            case PlaceUnavailable:
                line3 = QObject::tr("Place unavailable");
                break;
            default:
                break;
            }
            p->drawText(caption.left(), caption.top() + 2 * fm.height() + fm.ascent(),
                        fm.elidedText(line3, Qt::ElideRight, caption.width()));
        }
        p->restore();
    }

private:
    // A small label at `at` (top-left), styled like the library grid's badges.
    static void drawPill(QPainter *p, const ThemeColors &t, QPoint at, const QFont &base, const QString &text)
    {
        QFont font = base;
        font.setPointSizeF(7 * t.fontScale);   // grows with the text size
        font.setBold(true);
        const QFontMetrics fm(font);
        constexpr int padH = 6, pillH = 16;
        const QRect pill(at.x(), at.y(), fm.horizontalAdvance(text) + 2 * padH, pillH);
        p->save();
        p->setFont(font);
        p->setPen(Qt::NoPen);
        p->setBrush(t.badgeBackground);
        p->drawRoundedRect(pill, pillH / 2.0, pillH / 2.0);
        p->setPen(t.badgeText);
        p->drawText(pill, Qt::AlignCenter, text);
        p->restore();
    }

    // "GEO" at the picture's bottom-left (⤢ has the right), styled like the
    // library grid's badges.
    static void drawGeoPill(QPainter *p, const ThemeColors &t, const QRect &picture, const QFont &base)
    {
        QFont font = base;
        font.setPointSizeF(7 * t.fontScale);   // grows with the text size
        font.setBold(true);
        const QFontMetrics fm(font);
        const QString text = QStringLiteral("GEO");
        constexpr int padH = 6, pillH = 16;
        const QRect pill(picture.left() + 5, picture.bottom() - pillH - 4, fm.horizontalAdvance(text) + 2 * padH, pillH);
        p->save();
        p->setFont(font);
        p->setPen(Qt::NoPen);
        p->setBrush(t.badgeBackground);
        p->drawRoundedRect(pill, pillH / 2.0, pillH / 2.0);
        p->setPen(t.badgeText);
        p->drawText(pill, Qt::AlignCenter, text);
        p->restore();
    }
};

// "What is it?": a name for a photo (and the run it starts), with
// suggestions from the taxonomy as it's typed -- common and scientific names
// -- and the names already given this session. Free text is fine too.
class NamePopup : public QDialog
{
public:
    NamePopup(Application &app, const organise::Item &photoItem, const QString &current,
              const QStringList &recent, QWidget *parent)
        : QDialog(parent), m_app(app), m_item(photoItem),
          m_finder(app.database().connectionName()), m_recent(recent)
    {
        const QString photo = photoItem.baseName;
        setWindowTitle(tr("Name %1").arg(photo));
        auto *label = new QLabel(tr("What is <b>%1</b> — and the photos after it, up to the next "
                                    "named one?").arg(photo.toHtmlEscaped()),
                                 this);
        label->setWordWrap(true);
        m_edit = new QLineEdit(current, this);
        m_edit->setPlaceholderText(tr("Common or scientific name"));
        m_edit->setClearButtonEnabled(true);
        m_list = new QListWidget(this);
        m_list->setMinimumHeight(180);
        // iNaturalist's suggestions take the list's place until something is typed.
        auto *identify = new QPushButton(tr("&Identify"), this);
        m_identifyButton = identify;
        identify->setToolTip(tr("Ask iNaturalist's computer vision what this photo shows (I in "
                                "Organise, Alt+I here). The photo is sent to be scored, not posted."));
        connect(identify, &QPushButton::clicked, this, [this] { startIdentify(); });
        m_identify = new IdentifyPanel(app, this);
        m_identify->setNamesPhotos(true);
        m_identify->hide();
        connect(m_identify, &IdentifyPanel::chosen, this, [this](const taxonomy::Taxon &taxon) {
            m_chosen = IdentifyPanel::photoName(m_app, taxon);
            accept();
        });
        auto *hint = new QLabel(tr("↓ to choose a suggestion · Enter uses what's typed"), this);
        QPalette pal = hint->palette();
        pal.setColor(QPalette::WindowText, themeColors(currentThemeVariant()).mutedText);
        hint->setPalette(pal);

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        if (!current.isEmpty()) {
            QPushButton *clear = buttons->addButton(tr("Clear Name"), QDialogButtonBox::DestructiveRole);
            connect(clear, &QPushButton::clicked, this, [this] {
                m_chosen.clear();
                m_cleared = true;
                accept();
            });
        }
        connect(buttons, &QDialogButtonBox::accepted, this, [this] { acceptTyped(); });
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

        auto *layout = new QVBoxLayout(this);
        layout->addWidget(label);
        auto *editRow = new QHBoxLayout;
        editRow->addWidget(m_edit, 1);
        editRow->addWidget(identify);
        layout->addLayout(editRow);
        layout->addWidget(m_list, 1);
        layout->addWidget(m_identify, 1);
        layout->addWidget(hint);
        layout->addWidget(buttons);
        resize(520, 380);

        connect(m_edit, &QLineEdit::textEdited, this, [this] {
            m_identify->hide();
            m_list->show();
            refresh();
        });
        connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
            m_chosen = item->data(Qt::UserRole).toString();
            accept();
        });
        connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
            m_chosen = item->data(Qt::UserRole).toString();
            accept();
        });
        m_edit->installEventFilter(this);
        m_edit->selectAll();
        refresh();
    }

    QString chosen() const { return m_chosen; }
    bool cleared() const { return m_cleared; }
    // Basic features: no Identify (it needs an iNaturalist token).
    void hideIdentify() { m_identifyButton->hide(); }

    void startIdentify()
    {
        inat::IdentifyRequest request;
        request.key = m_item.previewPath;
        request.path = m_item.previewPath;
        if (m_item.hasGps())
            request.lonLat = QPointF(*m_item.longitude, *m_item.latitude);
        if (m_item.takenFromExif && m_item.taken.isValid())   // not a copy's file date
            request.date = m_item.taken.date();
        m_list->hide();
        m_identify->show();
        m_identify->identify(request);
        m_identify->focusList();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_edit && event->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent *>(event)->key();
            if ((key == Qt::Key_Down || key == Qt::Key_Up) && m_identify->isVisible()
                && m_identify->hasSuggestions()) {
                m_identify->focusList();
                return true;
            }
            if ((key == Qt::Key_Down || key == Qt::Key_Up) && m_list->count() > 0) {
                m_list->setFocus();
                m_list->setCurrentRow(key == Qt::Key_Down ? 0 : m_list->count() - 1);
                return true;
            }
            if (key == Qt::Key_Return || key == Qt::Key_Enter) {
                acceptTyped();
                return true;
            }
        }
        return QDialog::eventFilter(watched, event);
    }

private:
    void acceptTyped()
    {
        if (m_list->hasFocus() && m_list->currentItem()) {
            m_chosen = m_list->currentItem()->data(Qt::UserRole).toString();
            accept();
            return;
        }
        const QString text = m_edit->text().simplified();
        if (text.isEmpty())
            return;
        m_chosen = text;
        accept();
    }

    void add(const QString &label, const QString &value)
    {
        auto *item = new QListWidgetItem(label, m_list);
        item->setData(Qt::UserRole, value);
    }

    void refresh()
    {
        m_list->clear();
        const QString text = m_edit->text().simplified();
        const QString folded = text.toLower();
        for (const QString &r : m_recent) {
            if (text.isEmpty() || r.toLower().contains(folded))
                add(tr("%1   (named earlier)").arg(r), r);
        }
        if (text.size() < 2)
            return;
        QSet<QString> seen(m_recent.cbegin(), m_recent.cend());
        for (const match::TaxonCandidate &c : m_finder.search(text, 30)) {
            // The form that was typed: the common name, or the scientific one.
            const bool common = !c.commonName.isEmpty()
                                && c.commonName.toLower().contains(folded)
                                && !c.name.toLower().contains(folded);
            const QString value = common ? c.commonName : c.name;
            if (seen.contains(value))
                continue;
            seen.insert(value);
            const QString other = common ? c.name : c.commonName;
            add(other.isEmpty() ? QStringLiteral("%1   [%2]").arg(value, c.rank)
                                : QStringLiteral("%1  ·  %2   [%3]").arg(value, other, c.rank),
                value);
        }
    }

    Application &m_app;
    organise::Item m_item;
    match::CandidateFinder m_finder;
    QStringList m_recent;
    QLineEdit *m_edit = nullptr;
    QListWidget *m_list = nullptr;
    IdentifyPanel *m_identify = nullptr;
    QPushButton *m_identifyButton = nullptr;
    QString m_chosen;
    bool m_cleared = false;
};

} // namespace ui_organise

using namespace ui_organise;

OrganiseView::OrganiseView(Application &app, QWidget *parent) : QWidget(parent), m_app(app)
{
    // Buttons here can be reached with Tab, but a click leaves the keyboard
    // with the photos, so N, R, B and the rest carry on working.
    const auto tabOnly = [](QWidget *w) {
        w->setFocusPolicy(Qt::TabFocus);
        return w;
    };

    // ---- The slim line: the folder, its counts, how it's shown, Organise.
    // The folder, elided to fit (full path in its tooltip): sized to a long
    // path it would make the window's minimum width wider than the screen,
    // and the window manager then couldn't maximise it. Its menu opens
    // another.
    m_folderText = tr("No folder open");
    m_folderButton = new QToolButton(this);
    m_folderButton->setObjectName(QStringLiteral("organiseFolder"));
    m_folderButton->setPopupMode(QToolButton::InstantPopup);
    m_folderButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_folderButton->setMinimumWidth(60);
    tabOnly(m_folderButton);
    {
        QFont f = m_folderButton->font();
        f.setBold(true);
        m_folderButton->setFont(f);
    }
    auto *folderMenu = new QMenu(m_folderButton);
    connect(folderMenu, &QMenu::aboutToShow, this, [this, folderMenu] { fillFolderMenu(folderMenu); });
    m_folderButton->setMenu(folderMenu);

    m_counts = new QLabel(this);
    m_counts->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_counts->setMinimumWidth(40);

    m_filmstripButton = new QToolButton(this);
    m_filmstripButton->setText(tr("Filmstrip"));
    m_filmstripButton->setCheckable(true);
    m_filmstripButton->setChecked(true);
    m_filmstripButton->setProperty("toggle", true);
    m_gridButton = new QToolButton(this);
    m_gridButton->setText(tr("Grid"));
    m_gridButton->setCheckable(true);
    m_gridButton->setProperty("toggle", true);
    tabOnly(m_filmstripButton);
    tabOnly(m_gridButton);
    connect(m_filmstripButton, &QToolButton::clicked, this, [this] { setFilmstrip(true); });
    connect(m_gridButton, &QToolButton::clicked, this, [this] { setFilmstrip(false); });

    m_commitButton = new QPushButton(tr("Organise into Folders…"), this);
    m_commitButton->setToolTip(tr("Move each named run of photos into a folder of its name inside "
                                  "this folder, and rejects into \"Rejects\". File names are kept; "
                                  "it can be undone."));
    m_commitButton->setDefault(true);   // the job's last step: filled
    m_commitButton->setAutoDefault(false);
    tabOnly(m_commitButton);
    connect(m_commitButton, &QPushButton::clicked, this, &OrganiseView::commit);

    auto *slim = new QHBoxLayout;
    slim->addWidget(m_folderButton);
    slim->addWidget(m_counts, 1);
    slim->addWidget(m_filmstripButton);
    slim->addWidget(m_gridButton);
    slim->addSpacing(8);
    slim->addWidget(m_commitButton);

    m_scanProgress = new QProgressBar(this);
    m_scanProgress->setTextVisible(true);
    m_scanProgress->setFormat(tr("Finding photos…"));
    m_scanProgress->setRange(0, 0);
    m_scanProgress->hide();

    // ---- The stages, and the chosen one's tools.
    m_stepper = new OrganiseStepper(this);
    connect(m_stepper, &OrganiseStepper::stageChosen, this, [this](organise::Stage stage) {
        m_stageAuto = false;   // yours now: it stays until you choose another
        showStage(stage);
    });
    m_stagePages = new QStackedWidget(this);
    m_stagePages->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    const auto addPage = [this](const QList<QWidget *> &widgets) {
        auto *page = new QWidget(m_stagePages);
        auto *row = new QHBoxLayout(page);
        row->setContentsMargins(0, 0, 0, 0);
        for (QWidget *w : widgets) {
            w->setParent(page);
            row->addWidget(w);
        }
        m_stagePages->addWidget(page);
    };
    const auto note = [this] { return new NoteLabel(this); };

    // Bring in
    auto *fromCard = new QPushButton(tr("Import from Card…"), this);
    fromCard->setToolTip(tr("Copy the photos from a camera card into a folder for each day they were taken, "
                            "each copy checked against the original, then sort them here. The card is "
                            "never changed, and photos imported before are skipped."));
    connect(fromCard, &QPushButton::clicked, this, &OrganiseView::importFromCard);
    auto *open = new QPushButton(tr("Open Download Folder…"), this);
    connect(open, &QPushButton::clicked, this, &OrganiseView::chooseFolder);
    addPage({tabOnly(fromCard), tabOnly(open)});

    // Name & cull
    m_identifyRunsButton = new QPushButton(tr("Identify Runs…"), this);
    m_identifyRunsButton->setToolTip(tr("Find where new runs start (a gap between shots) among the "
                                        "unnamed photos loaded so far, and name them from iNaturalist's "
                                        "computer vision suggestions — checked by you first."));
    connect(m_identifyRunsButton, &QPushButton::clicked, this, &OrganiseView::identifyRuns);
    m_compareButton = new QPushButton(tr("Compare"), this);
    m_compareButton->setToolTip(tr("Two to four selected photos side by side (or the burst of the one "
                                   "selected), zoomed and panned together, to choose the sharpest. (C)"));
    connect(m_compareButton, &QPushButton::clicked, this, &OrganiseView::compare);
    m_nextUnsureButton = new QPushButton(tr("Next Not Sure"), this);
    m_nextUnsureButton->setToolTip(tr("Go to the next run whose name is marked not sure. (Shift+U)"));
    connect(m_nextUnsureButton, &QPushButton::clicked, this, &OrganiseView::goToNextUnsure);
    addPage({tabOnly(m_identifyRunsButton), tabOnly(m_compareButton), tabOnly(m_nextUnsureButton)});

    // Locate
    m_gpxButton = new QToolButton(this);
    m_gpxButton->setText(tr("GPX Track…"));
    m_gpxButton->setCheckable(true);
    m_gpxButton->setProperty("toggle", true);   // marked while a track is loaded (views.qss)
    connect(m_gpxButton, &QToolButton::clicked, this, &OrganiseView::chooseGpxTrack);
    updateGpxButton();
    m_placesButton = new QToolButton(this);
    m_placesButton->setText(tr("Places"));
    m_placesButton->setCheckable(true);
    m_placesButton->setProperty("toggle", true);
    m_placesButton->setToolTip(tr("Show where each photo with GPS was taken — the town or locality, "
                                  "looked up on OpenStreetMap for the photos in view. Photos with "
                                  "GPS are marked GEO."));
    connect(m_placesButton, &QToolButton::toggled, this, &OrganiseView::setShowPlaces);
    m_locateNote = note();
    m_geotagTrackButton = new QPushButton(tr("Geotag from the Track"), this);
    m_geotagTrackButton->hide();
    connect(m_geotagTrackButton, &QPushButton::clicked, this, [this] {
        geotagRows(rowsOnTrackWithoutLocation(), tr("Geotag from the GPS Track"));
        updateStages();
    });
    addPage({tabOnly(m_gpxButton), tabOnly(m_placesButton), m_locateNote, tabOnly(m_geotagTrackButton)});

    // Organise
    m_undoButton = new QPushButton(tr("Undo Organise…"), this);
    connect(m_undoButton, &QPushButton::clicked, this, &OrganiseView::undoLast);
    m_organiseNote = note();
    addPage({tabOnly(m_undoButton), m_organiseNote});

    // Library
    m_libraryNote = note();
    m_addToLibraryButton = new QPushButton(tr("Add to Library Now"), this);
    m_addToLibraryButton->setToolTip(tr("Catalogue the photos as they are, without organising them first."));
    m_addToLibraryButton->hide();
    connect(m_addToLibraryButton, &QPushButton::clicked, this, [this] {
        const QString folder = m_session.folder();
        QFile::remove(QDir(folder).filePath(QLatin1String(scan::FileScanner::kAwaitingOrganiseMarker)));
        updateStages();
        emit addToLibraryRequested(folder);
    });
    addPage({m_libraryNote, tabOnly(m_addToLibraryButton)});

    m_keyChips = new KeyChips(this);
    auto *keys = new QToolButton(this);
    keys->setText(tr("Keys…"));
    keys->setToolTip(tr("Every shortcut for sorting photos here. (?)"));
    tabOnly(keys);
    connect(keys, &QToolButton::clicked, this, &OrganiseView::showKeys);
    m_stageRow = new QWidget(this);
    auto *stageRow = new QHBoxLayout(m_stageRow);
    stageRow->setContentsMargins(0, 0, 0, 0);
    stageRow->addWidget(m_stagePages);
    stageRow->addSpacing(16);
    stageRow->addWidget(m_keyChips, 1);
    stageRow->addWidget(keys);

    // ---- The photos.
    m_model = new OrganiseModel(m_session, m_app.thumbnails(), this);
    m_delegate = new OrganiseDelegate(this);
    m_list = new QListView(this);
    m_list->setModel(m_model);
    m_list->setItemDelegate(m_delegate);
    m_list->setViewMode(QListView::IconMode);
    m_list->setMovement(QListView::Static);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setUniformItemSizes(true);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->viewport()->installEventFilter(this);
    m_list->installEventFilter(this);
    connect(m_list, &QListView::clicked, this, [this](const QModelIndex &index) {
        const QPoint at = m_list->viewport()->mapFromGlobal(QCursor::pos());
        if (m_delegate->zoomRect(m_list->visualRect(index)).contains(at))
            showFullSize(index.row());
    });
    // A double-click opens the viewer, as V does (the first click of it has
    // already selected the photo; on the corner button it's already open).
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    connect(m_list, &QListView::doubleClicked, this, [this](const QModelIndex &index) {
        const QPoint at = m_list->viewport()->mapFromGlobal(QCursor::pos());
        if (!m_delegate->zoomRect(m_list->visualRect(index)).contains(at))
            showFullSize(index.row());
    });
    connect(m_list, &QListView::customContextMenuRequested, this, &OrganiseView::contextMenuAt);

    // Under the filmstrip: the selected photo, large enough to tell what it is.
    m_preview = new QLabel(this);
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setMinimumHeight(120);
    // Ignored both ways: the photo is scaled to whatever space there is, and
    // must never ask for its own size (that would grow the window each time).
    m_preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    // How far through the folder: off the photo, at its top left.
    m_position = new QLabel(this);
    m_position->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_position->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    {
        QFont f = m_position->font();
        f.setBold(true);
        m_position->setFont(f);
    }
    m_previewCaption = new QLabel(this);
    m_previewCaption->setAlignment(Qt::AlignCenter);
    m_previewCaption->setWordWrap(true);   // wraps rather than widening the window
    m_previewCaption->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this] { updatePreview(); });
    connect(&m_app.thumbnails(), &thumb::ThumbnailCache::ready, this,
            [this](const QString &key, int px) {
                if (px == thumb::ThumbnailCache::kPreviewPx && key == m_previewKey)
                    updatePreview();
            });

    m_cardJob = new CardImportJob(this);
    connect(m_cardJob, &CardImportJob::finished, this, &OrganiseView::cardImportDone);

    m_photoColumn = new QVBoxLayout;
    m_photoColumn->setContentsMargins(0, 0, 0, 0);
    m_photoColumn->addWidget(m_list);
    m_photoColumn->addWidget(m_position);
    m_photoColumn->addWidget(m_preview, 1);
    m_photoColumn->addWidget(m_previewCaption);
    m_inspector = new OrganiseInspector(this);
    connect(m_inspector, &OrganiseInspector::actionRequested, this,
            [this](OrganiseInspector::Action action) { runInspectorAction(int(action)); });
    connect(m_list->selectionModel(), &QItemSelectionModel::selectionChanged, this, &OrganiseView::updateInspector);
    auto *photos = new QWidget(this);
    auto *body = new QHBoxLayout(photos);
    body->setContentsMargins(0, 0, 0, 0);
    body->addLayout(m_photoColumn, 1);
    body->addWidget(m_inspector);

    // ---- No folder open: a welcome card.
    auto *welcomePage = new QWidget(this);
    auto *card = new QFrame(welcomePage);
    card->setObjectName(QStringLiteral("organiseWelcome"));   // views.qss
    card->setMaximumWidth(620);
    auto *title = new QLabel(tr("Sort a day's photos"), card);
    {
        QFont f = title->font();
        f.setBold(true);
        f.setPointSizeF(f.pointSizeF() * 1.35);
        title->setFont(f);
    }
    auto *intro = new QLabel(tr("Bring the photos in from a camera card or a folder. Name the first photo of "
                                "each taxon as you go through them (the photos after it go with it), cull the "
                                "poor ones, and Organise puts each taxon in a folder of its own. It can all be "
                                "undone."),
                             card);
    intro->setWordWrap(true);
    auto *welcomeCard = new QPushButton(tr("Import from Card…"), card);
    welcomeCard->setDefault(true);
    welcomeCard->setAutoDefault(false);
    connect(welcomeCard, &QPushButton::clicked, this, &OrganiseView::importFromCard);
    auto *welcomeOpen = new QPushButton(tr("Open Download Folder…"), card);
    welcomeOpen->setAutoDefault(false);
    connect(welcomeOpen, &QPushButton::clicked, this, &OrganiseView::chooseFolder);
    auto *starts = new QHBoxLayout;
    starts->addWidget(welcomeCard);
    starts->addWidget(welcomeOpen);
    starts->addStretch(1);
    m_recentBox = new QWidget(card);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setSpacing(10);
    cardLayout->addWidget(title);
    cardLayout->addWidget(intro);
    cardLayout->addSpacing(4);
    cardLayout->addLayout(starts);
    cardLayout->addWidget(m_recentBox);
    auto *centred = new QGridLayout(welcomePage);
    centred->setRowStretch(0, 1);
    centred->setRowStretch(2, 3);
    centred->setColumnStretch(0, 1);
    centred->setColumnStretch(2, 1);
    centred->addWidget(card, 1, 1);

    m_bodyStack = new QStackedWidget(this);
    m_bodyStack->addWidget(photos);
    m_bodyStack->addWidget(welcomePage);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(slim);
    layout->addWidget(m_scanProgress);
    layout->addWidget(m_stepper);
    layout->addWidget(m_stageRow);
    layout->addWidget(m_bodyStack, 1);

    // Places are looked up for the photos in view once it settles.
    m_placeScan = new QTimer(this);
    m_placeScan->setSingleShot(true);
    m_placeScan->setInterval(200);
    connect(m_placeScan, &QTimer::timeout, this, &OrganiseView::lookUpNextPlace);
    connect(m_list->horizontalScrollBar(), &QScrollBar::valueChanged, m_placeScan, qOverload<>(&QTimer::start));
    connect(m_list->verticalScrollBar(), &QScrollBar::valueChanged, m_placeScan, qOverload<>(&QTimer::start));
    // Nearing the end of the photos loaded: the next page.
    for (QScrollBar *bar : {m_list->horizontalScrollBar(), m_list->verticalScrollBar()}) {
        connect(bar, &QScrollBar::valueChanged, this, &OrganiseView::maybeLoadMore);
        connect(bar, &QScrollBar::rangeChanged, this, &OrganiseView::maybeLoadMore);
    }
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this,
            &OrganiseView::maybeLoadMore);

    setFilmstrip(true);
    m_placesButton->setChecked(m_app.settings().organiseShowPlaces());
    updateCounts();
    showStage(organise::Stage::BringIn);
    updateBodyPage();
}

OrganiseView::~OrganiseView() = default;

void OrganiseView::reloadSettings()
{
    m_placesButton->setChecked(m_app.settings().organiseShowPlaces());
}

void OrganiseView::chooseFolder()
{
    QString start = m_session.folder();
    if (start.isEmpty())
        start = m_app.settings().organiseFolder();
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Open a Folder of New Photos"), start.isEmpty() ? QDir::homePath() : start);
    if (!dir.isEmpty())
        openFolder(dir);
}

void OrganiseView::openFolder(const QString &folder)
{
    if (m_loading)
        return;
    m_loading = true;
    ++m_loadGeneration;
    m_commitWhenLoaded = false;
    m_app.settings().setOrganiseFolder(folder);
    m_app.settings().addOrganiseRecentFolder(folder);
    updateBodyPage();
    m_folderText = QDir::toNativeSeparators(folder);
    m_folderButton->setToolTip(m_folderText);
    elideFolderLabel();
    setCounts(tr("Reading the photos…"));
    m_scanProgress->setRange(0, 0);
    m_scanProgress->setFormat(tr("Finding photos…"));
    m_scanProgress->show();
    m_commitButton->setEnabled(false);
    m_undoButton->setEnabled(false);
    m_identifyRunsButton->setEnabled(false);
    // The shots are listed (quick), then the first page of them read.
    struct FirstPage
    {
        QList<organise::Item> read;
        QList<organise::Item> pending;
    };
    auto *watcher = new QFutureWatcher<FirstPage>(this);
    connect(watcher, &QFutureWatcher<FirstPage>::progressRangeChanged, this,
            [this](int minimum, int maximum) {
                m_scanProgress->setRange(minimum, maximum);
                m_scanProgress->setFormat(maximum == 0 ? tr("Finding photos…")
                                                       : tr("%v / %m photos"));
            });
    connect(watcher, &QFutureWatcher<FirstPage>::progressValueChanged,
            m_scanProgress, &QProgressBar::setValue);
    connect(watcher, &QFutureWatcher<FirstPage>::finished, this, [this, watcher, folder] {
        watcher->deleteLater();
        m_loading = false;
        m_scanProgress->hide();
        FirstPage page = watcher->result();
        m_session.setItems(folder, std::move(page.read), std::move(page.pending));
        updateBodyPage();
        m_session.loadProgress();
        loadGpxTrack();
        m_model->reset();
        updateBursts();
        updateCellSize();
        updateCounts();
        // Where the job's got to: the first stage not done.
        showStage(updateStages().firstUnfinished);
        m_stageAuto = true;
        if (m_session.count() > 0) {
            // Carry on from the last photo named.
            int at = 0;
            for (int i = 0; i < m_session.count(); ++i) {
                if (!m_session.nameAt(i).isEmpty())
                    at = i;
            }
            m_list->setCurrentIndex(m_model->index(at));
            m_list->scrollTo(m_model->index(at), QAbstractItemView::PositionAtCenter);
        }
        m_list->setFocus();
        m_placeScan->start();
        maybeLoadMore();
    });
    watcher->setFuture(QtConcurrent::run([folder](QPromise<FirstPage> &promise) {
        promise.setProgressRange(0, 0);
        FirstPage page;
        page.pending = organise::OrganiseSession::listFolder(folder);
        const int first = organise::OrganiseSession::firstPageSize(folder, page.pending);
        promise.setProgressRange(0, first);
        page.read = page.pending.mid(0, first);
        page.pending.remove(0, first);
        for (int i = 0; i < page.read.size(); ++i) {
            organise::OrganiseSession::readMetadata(page.read[i]);
            promise.setProgressValue(i + 1);
        }
        organise::OrganiseSession::sortByTaken(page.read);
        promise.addResult(std::move(page));
    }));
}

void OrganiseView::maybeLoadMore()
{
    if (m_loading || m_loadingMore || m_session.pendingCount() == 0)
        return;
    // Within a few screens of the end, or the focus on one of the last 50
    // photos: early enough that the page is usually there before you are.
    const QScrollBar *bar = m_filmstrip ? m_list->horizontalScrollBar() : m_list->verticalScrollBar();
    const bool nearEnd = bar->maximum() - bar->value() <= 3 * bar->pageStep();
    if (nearEnd || m_list->currentIndex().row() >= m_session.count() - 50)
        loadMore();
}

void OrganiseView::loadMore(bool all)
{
    if (m_loadingMore || m_session.pendingCount() == 0)
        return;
    m_loadingMore = true;
    const int generation = m_loadGeneration;
    QList<organise::Item> batch =
        m_session.pending().mid(0, all ? m_session.pendingCount() : organise::OrganiseSession::kPageSize);
    m_scanProgress->setRange(0, int(batch.size()));
    m_scanProgress->setValue(0);
    m_scanProgress->setFormat(all ? tr("Reading the rest of the photos before organising… %v / %m")
                                  : tr("Loading more photos… %v / %m"));
    m_scanProgress->show();
    auto *watcher = new QFutureWatcher<QList<organise::Item>>(this);
    connect(watcher, &QFutureWatcher<QList<organise::Item>>::progressValueChanged,
            m_scanProgress, &QProgressBar::setValue);
    connect(watcher, &QFutureWatcher<QList<organise::Item>>::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        if (generation != m_loadGeneration) {
            m_loadingMore = false;
            return;   // another folder (or this one again) has been opened since
        }
        m_scanProgress->hide();
        const QList<organise::Item> read = watcher->result();
        const int from = m_session.count();
        if (!read.isEmpty()) {
            m_model->appendRows(from, from + int(read.size()) - 1, [&] { m_session.appendItems(read); });
            m_model->runChanged(from - 1);   // the last run carries on into them
        }
        m_loadingMore = false;
        updateCounts();
        updateBursts();
        if (m_commitWhenLoaded) {
            if (m_session.pendingCount() > 0) {
                loadMore(true);
            } else {
                m_commitWhenLoaded = false;
                commit();
            }
            return;
        }
        m_placeScan->start();
        maybeLoadMore();
    });
    watcher->setFuture(QtConcurrent::run([batch](QPromise<QList<organise::Item>> &promise) mutable {
        promise.setProgressRange(0, int(batch.size()));
        for (int i = 0; i < batch.size(); ++i) {
            organise::OrganiseSession::readMetadata(batch[i]);
            promise.setProgressValue(i + 1);
        }
        promise.addResult(std::move(batch));
    }));
}

void OrganiseView::setFilmstrip(bool on)
{
    m_filmstrip = on;
    m_filmstripButton->setChecked(on);
    m_gridButton->setChecked(!on);
    m_list->setFlow(on ? QListView::LeftToRight : QListView::LeftToRight);
    m_list->setWrapping(!on);
    m_list->setHorizontalScrollBarPolicy(on ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff);
    m_list->setVerticalScrollBarPolicy(on ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
    m_preview->setVisible(on);
    m_previewCaption->setVisible(on);
    // Above the preview in the filmstrip; above the photos in the grid.
    m_photoColumn->removeWidget(m_position);
    m_photoColumn->insertWidget(m_photoColumn->indexOf(m_list) + (on ? 1 : 0), m_position);
    // The strip is a band across the top; the grid fills the view.
    if (!on)
        m_list->setMaximumHeight(QWIDGETSIZE_MAX);
    m_list->setSizePolicy(QSizePolicy::Expanding, on ? QSizePolicy::Fixed : QSizePolicy::Expanding);
    updateCellSize();
    updatePreview();
    if (m_list->currentIndex().isValid())
        m_list->scrollTo(m_list->currentIndex(), QAbstractItemView::PositionAtCenter);
    m_placeScan->start();
}

void OrganiseView::setShowPlaces(bool on)
{
    m_placesButton->setChecked(on);
    m_app.settings().setOrganiseShowPlaces(on);
    m_model->showPlaces = on;
    m_delegate->showPlaces = on;
    updateCellSize();
    m_model->allChanged();
    updatePreview();
    if (on)
        m_placeScan->start();
}

QList<int> OrganiseView::visibleRows() const
{
    QList<int> rows;
    const QRect view = m_list->viewport()->rect();
    for (int i = 0; i < m_session.count(); ++i) {
        if (m_list->visualRect(m_model->index(i)).intersects(view))
            rows << i;
    }
    // The selected photo first, then outwards from it.
    const int current = m_list->currentIndex().row();
    if (current >= 0)
        std::stable_sort(rows.begin(), rows.end(),
                         [current](int a, int b) { return std::abs(a - current) < std::abs(b - current); });
    return rows;
}

void OrganiseView::lookUpNextPlace()
{
    if (!m_model->showPlaces || m_placeInFlight || !isVisible())
        return;
    geo::LocalityStore store(m_app.database().connectionName());
    // From what's in view now: anything scrolled away since isn't wanted.
    for (int row : visibleRows()) {
        const organise::Item &item = m_session.items().at(row);
        const QString key = placeKey(item);
        if (key.isEmpty() || m_model->places.contains(key) || m_model->unavailable.contains(key))
            continue;
        // Known from the library's photos: no need to ask.
        if (const std::optional<QString> cached = store.lookup(*item.latitude, *item.longitude)) {
            m_model->places.insert(key, *cached);
            m_model->placeChanged(key);
            if (row == m_list->currentIndex().row())
                updatePreview();
            continue;
        }
        // One at a time (Nominatim allows a request a second); then the next.
        m_placeInFlight = true;
        const double lat = *item.latitude, lon = *item.longitude;
        QPointer<OrganiseView> self(this);
        m_app.geocoder().reverseGeocode(lat, lon, [self, key, lat, lon](net::Outcome<QString> out) {
            if (!self)
                return;
            self->m_placeInFlight = false;
            if (out.ok()) {
                self->m_model->places.insert(key, out.value);
                // Kept in the catalogue too, when it may be changed, so the
                // library's map and filters know the place later.
                if (self->m_app.catalogueEditable())
                    geo::LocalityStore(self->m_app.database().connectionName()).upsertLocality(lat, lon, out.value);
            } else {
                self->m_model->unavailable.insert(key);
            }
            self->m_model->placeChanged(key);
            self->updatePreview();
            self->lookUpNextPlace();
        });
        return;
    }
}

void OrganiseView::updateCellSize()
{
    QSize cell;
    if (m_filmstrip) {
        // A band of 3:2 frames, about a third of the view's height.
        const int h = std::clamp(height() * 3 / 10, 200, 320);
        const int imageH = h - OrganiseDelegate::kBand - m_delegate->captionHeight() - 2 * OrganiseDelegate::kMargin - 12;
        cell = QSize(imageH * 3 / 2 + 2 * OrganiseDelegate::kMargin + 12, h);
        m_list->setFixedHeight(h + m_list->horizontalScrollBar()->sizeHint().height() + 2 * m_list->frameWidth() + 2);
    } else {
        cell = QSize(260, 240 + (m_delegate->showPlaces ? OrganiseDelegate::kCaptionLine : 0));
    }
    if (cell != m_delegate->cell) {
        m_delegate->cell = cell;
        m_list->setGridSize(cell);
        m_list->doItemsLayout();
    }
}

void OrganiseView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    elideFolderLabel();
    updateCellSize();
    updatePreview();
    m_placeScan->start();
}

void OrganiseView::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_placeScan->start();   // places not looked up while away
    // The first time it's shown, back to the folder last opened, as it was
    // left (its names and rejects are kept in it). Not before: PhotoLife
    // starting in another view doesn't read it.
    if (!m_reopenTried) {
        m_reopenTried = true;
        const QString last = m_app.settings().organiseFolder();
        if (m_session.folder().isEmpty() && !m_loading && !last.isEmpty() && QFileInfo(last).isDir()) {
            QTimer::singleShot(0, this, [this, last] {
                if (m_session.folder().isEmpty() && !m_loading)
                    openFolder(last);
            });
            return;
        }
    }
    if (m_bodyStack->currentIndex() == 1)
        updateWelcome();   // a recent folder may have gone, or come back
}

void OrganiseView::elideFolderLabel()
{
    // The folder gets up to two fifths of the line; the counts what's left.
    const int room = std::max(60, width() * 2 / 5);
    m_folderButton->setText(m_folderButton->fontMetrics()
                                .elidedText(m_folderText, Qt::ElideMiddle, room)
                                .replace(QLatin1Char('&'), QStringLiteral("&&")));
    m_counts->setText(m_counts->fontMetrics().elidedText(m_countsText, Qt::ElideRight, std::max(40, m_counts->width())));
}

void OrganiseView::setCounts(const QString &text)
{
    m_countsText = text;
    m_counts->setToolTip(text);
    elideFolderLabel();
}

void OrganiseView::fillFolderMenu(QMenu *menu)
{
    menu->clear();
    // The folders opened lately, but the one that's open.
    const QString open = QDir::cleanPath(m_session.folder());
    bool any = false;
    for (const QString &path : m_app.settings().organiseRecentFolders()) {
        if (path == open)
            continue;
        const QFileInfo info(path);
        QAction *a = menu->addAction(QStringLiteral("%1  —  %2")
                                         .arg(info.fileName(), QDir::toNativeSeparators(info.absolutePath()))
                                         .replace(QLatin1Char('&'), QStringLiteral("&&")),
                                     this, [this, path] { openFolder(path); });
        a->setToolTip(QDir::toNativeSeparators(path));
        any = true;
    }
    if (any)
        menu->addSeparator();
    menu->addAction(tr("Open Download Folder…"), this, &OrganiseView::chooseFolder);
    menu->addAction(tr("Import from Card…"), this, &OrganiseView::importFromCard);
    menu->addSeparator();
    QAction *show = menu->addAction(tr("Show in File Manager"), this, [this] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_session.folder()));
    });
    show->setEnabled(!m_session.folder().isEmpty());
}

void OrganiseView::updatePosition()
{
    const int row = m_list->currentIndex().row();
    if (row < 0 || row >= m_session.count()) {
        m_position->clear();
        return;
    }
    const int total = m_session.count() + m_session.pendingCount();
    m_position->setText(tr("Photo %1 of %2").arg(QLocale().toString(row + 1), QLocale().toString(total)));
}

void OrganiseView::updatePreview()
{
    updatePosition();
    updateInspector();
    if (!m_filmstrip)
        return;
    const int row = m_list->currentIndex().row();
    if (row < 0 || row >= m_session.count()) {
        m_preview->clear();
        m_previewCaption->clear();
        m_previewKey.clear();
        return;
    }
    const organise::Item &item = m_session.items().at(row);
    m_previewKey = thumb::ThumbnailCache::keyFor({}, item.previewPath);
    const QPixmap px = m_app.thumbnails().thumbnail({}, item.previewPath, thumb::ThumbnailCache::kPreviewPx);
    if (px.isNull()) {
        m_preview->setText(tr("Loading…"));
    } else {
        const qreal dpr = devicePixelRatioF();
        QPixmap scaled = px.scaled(m_preview->size() * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(dpr);
        m_preview->setPixmap(scaled);
    }
    const QString run = m_session.runName(row);
    const QString place = m_model->showPlaces ? m_model->places.value(placeKey(item)) : QString();
    m_previewCaption->setText(
        QStringLiteral("<b>%1</b> · %2 · %3%4%5%6")
            .arg(item.baseName.toHtmlEscaped(), item.kinds.join(QLatin1Char('+')),
                 QLocale().toString(item.taken, QLocale::LongFormat).toHtmlEscaped(),
                 place.isEmpty() ? QString() : QStringLiteral(" · ") + place.toHtmlEscaped(),
                 run.isEmpty() ? tr(" · not named yet")
                               : QStringLiteral(" · <b>%1</b>").arg(run.toHtmlEscaped())
                                     + (m_session.isUnsure(row) ? tr(" (not sure)") : QString())
                                     + (m_session.notesAt(row).isEmpty()
                                            ? QString()
                                            : QStringLiteral(" · <i>%1</i>").arg(m_session.notesAt(row).summary().toHtmlEscaped())),
                 m_session.isRejected(row) ? tr(" · <span style='color:%1'>reject</span>").arg(currentThemeColors().statusErr.name())
                 : m_session.isBest(row)   ? tr(" · ★ best shot")
                                           : QString()));
}

void OrganiseView::updateCounts()
{
    const bool open = !m_session.folder().isEmpty();
    // Say plainly what Undo covers: a whole organise, every folder of it.
    const organise::OrganiseMover::UndoPreview undo =
        open ? organise::OrganiseMover::previewUndo(m_session.folder()) : organise::OrganiseMover::UndoPreview{};
    m_organisedHere = !undo.folders.isEmpty();
    m_undoButton->setEnabled(!undo.folders.isEmpty());
    m_undoButton->setToolTip(
        undo.folders.isEmpty()
            ? tr("Nothing to undo: no Organise into Folders has been done here.")
            : tr("Puts back everything the organise of %1 moved: %Ln photo(s) from %2 folder(s) — "
                 "not just one taxon. Shows the list before doing anything.",
                 nullptr, undo.shots)
                  .arg(QLocale().toString(undo.when, QLocale::ShortFormat))
                  .arg(undo.folders.size()));
    updatePosition();
    if (!open || m_session.count() == 0) {
        setCounts(open ? tr("No photos in this folder") : QString());
        m_commitButton->setEnabled(false);
        m_identifyRunsButton->setEnabled(false);
        m_nextUnsureButton->setEnabled(false);
        updateStages();
        return;
    }
    const organise::OrganisePlan plan = m_session.plan();
    const int total = m_session.count() + m_session.pendingCount();
    setCounts((m_session.pendingCount() > 0
                           ? tr("%1 of %Ln photo(s) loaded — more as you scroll", nullptr, total)
                                 .arg(QLocale().toString(m_session.count()))
                           : tr("%Ln photo(s)", nullptr, m_session.count()))
                      + QStringLiteral(" · ")
                      + tr("%Ln taxa", nullptr, int(plan.folders.size())) + QStringLiteral(" · ")
                      + tr("%Ln reject(s)", nullptr, int(plan.rejects.size())) + QStringLiteral(" · ")
                      + tr("%Ln unnamed", nullptr, plan.unnamed)
                      + (m_session.unsureCount() > 0
                             ? QStringLiteral(" · ") + tr("%Ln not sure", nullptr, m_session.unsureCount())
                             : QString())
                      + (m_session.bestShots().isEmpty()
                             ? QString()
                             : QStringLiteral(" · ") + tr("%Ln best", nullptr, int(m_session.bestShots().size()))));
    m_commitButton->setEnabled(!plan.folders.isEmpty() || !plan.rejects.isEmpty());
    m_identifyRunsButton->setEnabled(!m_session.proposedRunStarts(3600).isEmpty());
    m_nextUnsureButton->setEnabled(m_session.unsureCount() > 0);
    updateStages(&plan);
}

void OrganiseView::setAdvanced(bool advanced)
{
    m_advanced = advanced;
    m_identifyRunsButton->setVisible(advanced);
    m_inspector->setAdvanced(advanced);
    m_keyChips->setKeys(keysFor(m_stepper->stage(), advanced));
    if (m_keys)
        m_keys->close();   // made again, with or without Identify, when next asked for
}

void OrganiseView::identifyRuns()
{
    if (m_session.count() == 0)
        return;
    IdentifyRunsDialog dialog(m_app, m_session, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QList<QPair<int, QString>> names = dialog.names();
    for (const auto &[row, name] : names) {
        // Proposed only where no name covered it; one named just now may.
        if (row < m_session.count() && m_session.nameAt(row).isEmpty())
            m_session.setName(row, name);
    }
    for (const auto &[row, name] : names)
        changed(row);
}

void OrganiseView::changed(int row)
{
    m_stageAuto = false;   // you've started: the stage stays put
    m_model->runChanged(row);
    m_session.saveProgress();
    updateCounts();
    updatePreview();
}

bool OrganiseView::nameAt(int row, bool identify, QWidget *over)
{
    if (row < 0 || row >= m_session.count())
        return false;
    const organise::Item &item = m_session.items().at(row);
    NamePopup popup(m_app, item, m_session.nameAt(row), m_session.recentNames(), over ? over : this);
    if (!m_advanced)
        popup.hideIdentify();
    else if (identify)
        popup.startIdentify();
    if (over) {
        // Over the viewer, which may be full screen.
        popup.move(over->geometry().center() - popup.rect().center());
    } else {
        // Beside the photo it names.
        const QRect r = m_list->visualRect(m_model->index(row));
        QPoint at = m_list->viewport()->mapToGlobal(QPoint(r.right() + 4, r.top()));
        popup.move(at);
    }
    if (popup.exec() != QDialog::Accepted)
        return false;
    m_session.setName(row, popup.cleared() ? QString() : popup.chosen());
    changed(row);
    return true;
}

void OrganiseView::refreshViewer(int row)
{
    if (!m_viewer)
        return;
    // A name carries on to the photos after it, so their captions change too.
    for (int i = 0; i < m_session.count(); ++i)
        m_viewer->updateItem(i, viewerItem(i));
    const QModelIndex at = m_model->index(row);
    m_list->setCurrentIndex(at);
    m_list->scrollTo(at);
}

void OrganiseView::toggleRejected(int row)
{
    const QModelIndexList rows = row >= 0 && row < m_session.count()
                                     ? QModelIndexList{m_model->index(row)}
                                     : m_list->selectionModel()->selectedIndexes();
    if (rows.isEmpty())
        return;
    // All rejected: un-reject; otherwise reject them all.
    bool all = true;
    for (const QModelIndex &i : rows)
        all = all && m_session.isRejected(i.row());
    int first = m_session.count();
    for (const QModelIndex &i : rows) {
        m_session.setRejected(i.row(), !all);
        first = std::min(first, i.row());
    }
    changed(first);
    // On to the next photo, as when culling.
    if (rows.size() == 1 && rows.first().row() + 1 < m_session.count()) {
        const QModelIndex next = m_model->index(rows.first().row() + 1);
        m_list->setCurrentIndex(next);
        m_list->scrollTo(next);
    }
}

void OrganiseView::toggleNamingEnd(int row)
{
    if (row < 0 || row >= m_session.count())
        return;
    const QString taxon = m_session.runName(row);
    if (taxon.isEmpty() && !m_session.isNamingEndAt(row)) {
        emit statusMessage(tr("This photo isn't named yet, so it can't be the last of a taxon."), 6000);
        return;
    }
    m_session.setNamingEndAt(row, !m_session.isNamingEndAt(row));
    const QString photo = m_session.items().at(row).baseName;
    emit statusMessage(m_session.isNamingEndAt(row)
                           ? tr("%1 is the last photo of \u201c%2\u201d — the photos after it are "
                                "unnamed until you name the next taxon.").arg(photo, taxon)
                           : tr("%1 is no longer the last photo of \u201c%2\u201d — the name "
                                "carries on to the next named photo.").arg(photo, taxon),
                       8000);
    changed(row);
}

void OrganiseView::toggleBest()
{
    const QModelIndexList rows = m_list->selectionModel()->selectedIndexes();
    if (rows.isEmpty())
        return;
    // All best shots already: unmark; otherwise mark them all.
    bool all = true;
    for (const QModelIndex &i : rows)
        all = all && m_session.isBest(i.row());
    int first = m_session.count();
    for (const QModelIndex &i : rows) {
        m_session.setBest(i.row(), !all);
        first = std::min(first, i.row());
    }
    emit statusMessage(all ? tr("No longer a best shot.", nullptr, int(rows.size()))
                           : tr("%n best shot(s) — rated 5 stars when organised, so the library "
                                "takes them as Best Shots when you add them.", nullptr, int(rows.size())),
                       6000);
    changed(first);
}

ImageViewer::Item OrganiseView::viewerItem(int row) const
{
    const organise::Item &it = m_session.items().at(row);
    ImageViewer::Item v;
    v.path = it.previewPath;
    v.title = it.baseName;
    const QString run = m_session.runName(row);
    const QString place = m_model->showPlaces ? m_model->places.value(placeKey(it)) : QString();
    v.caption = it.baseName + QStringLiteral(" · ") + it.kinds.join(QLatin1Char('+'))
                + QStringLiteral(" · ") + QLocale().toString(it.taken, QLocale::ShortFormat)
                + (place.isEmpty() ? QString() : QStringLiteral(" · ") + place)
                + (run.isEmpty() ? QString() : QStringLiteral("\n") + run)
                + (m_session.isUnsure(row) ? tr(" (not sure)") : QString())
                + (m_session.notesAt(row).isEmpty() ? QString() : QStringLiteral(" · ") + m_session.notesAt(row).summary())
                + (m_session.isBest(row) ? tr(" · ★ best shot") : QString());
    v.canReject = true;
    v.rejected = m_session.isRejected(row);
    v.canName = true;
    v.canIdentify = m_advanced;
    v.hasGps = it.hasGps();
    if (it.hasGps()) {
        v.latitude = *it.latitude;
        v.longitude = *it.longitude;
    }
    if (it.takenFromExif)
        v.taken = it.taken.date();
    v.species = m_session.nameAt(row);   // the name it's given here
    v.bestShot = m_session.isBest(row);
    v.folder = QFileInfo(it.previewPath).absolutePath();
    return v;
}

void OrganiseView::setLocationOnMap()
{
    QList<int> rows;
    for (const QModelIndex &i : m_list->selectionModel()->selectedIndexes())
        rows << i.row();
    std::sort(rows.begin(), rows.end());
    if (rows.isEmpty())
        return;
    QList<GeotagDialog::Photo> photos;
    QSet<int> chosen;
    QDateTime from, to;
    for (int r : std::as_const(rows)) {
        const organise::Item &it = m_session.items().at(r);
        GeotagDialog::Photo p;
        p.path = it.previewPath;
        p.label = it.baseName;
        p.taken = it.taken;
        p.latitude = it.latitude;
        p.longitude = it.longitude;
        p.isRaw = std::any_of(it.files.cbegin(), it.files.cend(), [](const QString &f) {
            return scan::FileScanner::rawExtensions().contains(QFileInfo(f).suffix().toLower());
        });
        photos << p;
        chosen.insert(r);
        from = from.isValid() ? std::min(from, it.taken) : it.taken;
        to = to.isValid() ? std::max(to, it.taken) : it.taken;
    }
    // Clues: the other photos with a location taken within a few hours.
    QList<GeotagDialog::Clue> clues;
    for (int i = 0; i < m_session.count(); ++i) {
        const organise::Item &it = m_session.items().at(i);
        if (chosen.contains(i) || !it.hasGps())
            continue;
        if (from.isValid() && (it.taken < from.addSecs(-6 * 3600) || it.taken > to.addSecs(6 * 3600)))
            continue;
        clues << GeotagDialog::Clue{*it.latitude, *it.longitude, it.baseName, it.taken};
    }

    GeotagDialog dialog(m_app, photos, clues, this);
    dialog.setTrack(m_track, m_session.gpxOffsetSeconds());
    if (dialog.exec() != QDialog::Accepted)
        return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QStringList failures;
    int set = 0;
    for (int r : std::as_const(rows)) {
        if (m_session.items().at(r).hasGps() && !dialog.replaceExisting())
            continue;
        const geo::GeotagWriter::Result result =
            m_session.setLocation(r, dialog.latitude(), dialog.longitude(), dialog.rawMode());
        failures << result.failures;
        ++set;
        m_model->runChanged(r);
    }
    QApplication::restoreOverrideCursor();
    if (!failures.isEmpty())
        QMessageBox::warning(this, tr("Set Location on Map"),
                             tr("The location couldn't be written into %n file(s):\n\n%1", nullptr,
                                int(failures.size()))
                                 .arg(failures.mid(0, 10).join(QLatin1Char('\n'))));
    emit statusMessage(tr("Set the location of %n photo(s).", nullptr, set), 6000);
    updatePreview();
    updateStages();
    m_placeScan->start();
}

void OrganiseView::loadGpxTrack()
{
    m_track = {};
    updateGpxButton();
    updateStages();
    const QString path = m_session.gpxPath();
    if (path.isEmpty()) {
        findTrackInTracksFolder();
        return;
    }
    // Read off the GUI thread: a long trip's track can be many megabytes.
    // A folder opened meanwhile drops this answer.
    const int generation = m_loadGeneration;
    auto *watcher = new QFutureWatcher<geo::GpxTrack>(this);
    connect(watcher, &QFutureWatcher<geo::GpxTrack>::finished, this, [this, watcher, generation, path] {
        watcher->deleteLater();
        if (generation != m_loadGeneration || path != m_session.gpxPath())
            return;
        m_track = watcher->result();
        updateGpxButton();
        const organise::StageReport report = updateStages();
        if (m_stageAuto)
            showStage(report.firstUnfinished);   // the track may have photos to place
    });
    watcher->setFuture(QtConcurrent::run([path] { return geo::GpxTrack::load(path); }));
}

void OrganiseView::updateGpxButton()
{
    const bool loaded = m_track.hasTimes();
    m_gpxButton->setChecked(loaded);
    m_gpxButton->setEnabled(!m_session.folder().isEmpty());
    QString tip = tr("Choose the GPS track (a .gpx file from a phone or GPS unit) recorded while these "
                     "photos were taken. Right-click photos → Create Geotag from GPX then gives each the "
                     "track's position at the time it was taken, and Set Location on Map shows the track.");
    if (loaded)
        tip += tr("\n\nNow: %1 (%n point(s))", nullptr, m_track.pointCount())
                   .arg(QFileInfo(m_session.gpxPath()).fileName());
    else if (!m_session.gpxPath().isEmpty())
        tip += tr("\n\n%1 couldn't be read, or has no times in it.").arg(QFileInfo(m_session.gpxPath()).fileName());
    m_gpxButton->setToolTip(tip);
}

int OrganiseView::photosOnTrack(const geo::GpxTrack &track, int offsetSeconds) const
{
    int n = 0;
    for (const organise::Item &it : m_session.items()) {
        if (it.taken.isValid() && track.positionAt(it.taken.addSecs(offsetSeconds).toUTC()))
            ++n;
    }
    return n;
}

void OrganiseView::chooseGpxTrack()
{
    updateGpxButton();   // the click toggled it: it shows the track, not the click
    if (m_session.folder().isEmpty())
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("GPX Track"));
    QString path = m_session.gpxPath();
    geo::GpxTrack track = m_track;

    auto *intro = new QLabel(tr("The GPS track recorded while this folder's photos were taken. Each "
                                "photo's time is looked up in it to find where the photo was taken."),
                             &dialog);
    intro->setWordWrap(true);
    auto *file = new QLabel(&dialog);
    file->setTextInteractionFlags(Qt::TextSelectableByMouse);
    file->setWordWrap(true);
    auto *choose = new QPushButton(tr("Choose…"), &dialog);
    auto *remove = new QPushButton(tr("Remove"), &dialog);
    auto *summary = new QLabel(&dialog);
    summary->setWordWrap(true);
    auto *sign = new QComboBox(&dialog);
    sign->addItem(tr("Add"), 1);
    sign->addItem(tr("Subtract"), -1);
    auto *hours = new QSpinBox(&dialog);
    hours->setRange(0, 23);
    hours->setSuffix(tr(" h"));
    auto *minutes = new QSpinBox(&dialog);
    minutes->setRange(0, 59);
    minutes->setSuffix(tr(" min"));
    const int saved = m_session.gpxOffsetSeconds();
    sign->setCurrentIndex(saved < 0 ? 1 : 0);
    hours->setValue(std::abs(saved) / 3600);
    minutes->setValue(std::abs(saved) % 3600 / 60);
    auto *clock = new QHBoxLayout;
    clock->addWidget(sign);
    clock->addWidget(hours);
    clock->addWidget(minutes);
    clock->addWidget(new QLabel(tr("to the photos' times"), &dialog));
    clock->addStretch(1);
    auto *clockNote = new QLabel(tr("Leave at 0 when the camera's clock was right and set to this computer's "
                                    "time zone. Otherwise: add hours if the camera was behind the local time "
                                    "here (photos taken further west read earlier), subtract if it was ahead."),
                                 &dialog);
    clockNote->setWordWrap(true);
    QPalette muted = clockNote->palette();
    muted.setColor(QPalette::WindowText, themeColors(currentThemeVariant()).mutedText);
    clockNote->setPalette(muted);
    auto *covered = new QLabel(&dialog);
    covered->setWordWrap(true);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    auto offset = [sign, hours, minutes] {
        return sign->currentData().toInt() * (hours->value() * 3600 + minutes->value() * 60);
    };
    QString loadError;
    auto refresh = [&] {
        const QLocale locale;
        file->setText(path.isEmpty() ? tr("<i>No track chosen.</i>")
                                     : QDir::toNativeSeparators(path).toHtmlEscaped());
        remove->setEnabled(!path.isEmpty());
        for (QWidget *w : {static_cast<QWidget *>(sign), static_cast<QWidget *>(hours), static_cast<QWidget *>(minutes)})
            w->setEnabled(track.hasTimes());
        if (path.isEmpty()) {
            summary->clear();
            covered->clear();
            return;
        }
        if (track.isEmpty()) {
            summary->setText(tr("This file can't be used: %1.").arg(loadError.isEmpty() ? tr("it has no track points") : loadError));
            covered->clear();
            return;
        }
        if (!track.hasTimes()) {
            summary->setText(tr("%n point(s), but none has a time, so photos can't be matched to it. "
                                "It can still be seen in Set Location on Map.", nullptr, track.pointCount()));
            covered->clear();
            return;
        }
        summary->setText(tr("%n point(s), from %1 to %2 (this computer's time).", nullptr, track.pointCount())
                             .arg(locale.toString(track.start().toLocalTime(), QStringLiteral("d MMM yyyy HH:mm:ss")),
                                  locale.toString(track.end().toLocalTime(), track.start().toLocalTime().date() == track.end().toLocalTime().date()
                                                                                 ? QStringLiteral("HH:mm:ss")
                                                                                 : QStringLiteral("d MMM yyyy HH:mm:ss"))));
        const int total = m_session.count();
        const int on = photosOnTrack(track, offset());
        QString text = tr("<b>%1 of %n photo(s)</b> were taken within 5 minutes of a track point.", nullptr, total).arg(on);
        if (m_session.pendingCount() > 0)
            text += QStringLiteral(" ") + tr("(%n more in the folder haven't been read yet.)", nullptr, m_session.pendingCount());
        if (on == 0 && total > 0) {
            const QDateTime first = m_session.items().first().taken, last = m_session.items().last().taken;
            text += QStringLiteral("<br>")
                    + tr("The photos read %1 to %2: if that's the same outing, the camera's clock or time zone "
                         "was different, so set the correction above.")
                          .arg(locale.toString(first, QStringLiteral("d MMM yyyy HH:mm")),
                               locale.toString(last, QStringLiteral("d MMM yyyy HH:mm")));
        }
        covered->setText(text);
    };
    connect(choose, &QPushButton::clicked, &dialog, [&] {
        const QString start = path.isEmpty() ? m_session.folder() : QFileInfo(path).absolutePath();
        const QString picked = QFileDialog::getOpenFileName(&dialog, tr("Choose a GPX Track"), start,
                                                            tr("GPS tracks (*.gpx *.GPX);;All files (*)"));
        if (picked.isEmpty())
            return;
        path = picked;
        loadError.clear();
        QApplication::setOverrideCursor(Qt::WaitCursor);
        track = geo::GpxTrack::load(path, &loadError);
        QApplication::restoreOverrideCursor();
        refresh();
    });
    connect(remove, &QPushButton::clicked, &dialog, [&] {
        path.clear();
        track = {};
        refresh();
    });
    connect(sign, &QComboBox::currentIndexChanged, &dialog, [&] { refresh(); });
    connect(hours, &QSpinBox::valueChanged, &dialog, [&] { refresh(); });
    connect(minutes, &QSpinBox::valueChanged, &dialog, [&] { refresh(); });

    auto *fileRow = new QHBoxLayout;
    fileRow->addWidget(file, 1);
    fileRow->addWidget(choose);
    fileRow->addWidget(remove);
    auto *form = new QFormLayout;
    form->addRow(tr("Track file:"), fileRow);
    form->addRow(QString(), summary);
    form->addRow(tr("Camera clock:"), clock);
    form->addRow(QString(), clockNote);
    form->addRow(QString(), covered);
    auto *tracksFolder = new QLineEdit(QDir::toNativeSeparators(m_app.settings().gpxTracksFolder()), &dialog);
    tracksFolder->setPlaceholderText(tr("optional: where your phone's tracks are saved"));
    tracksFolder->setToolTip(tr("When a folder of photos has no .gpx file of its own, PhotoLife looks here for a "
                                "track recorded while they were taken, and offers to geotag them from it."));
    auto *chooseTracks = new QPushButton(tr("Choose…"), &dialog);
    chooseTracks->setAutoDefault(false);
    connect(chooseTracks, &QPushButton::clicked, &dialog, [&dialog, tracksFolder] {
        const QString dir = QFileDialog::getExistingDirectory(&dialog, tr("Folder of GPS Tracks"),
                                                              QDir::fromNativeSeparators(tracksFolder->text()));
        if (!dir.isEmpty())
            tracksFolder->setText(QDir::toNativeSeparators(dir));
    });
    auto *tracksRow = new QHBoxLayout;
    tracksRow->addWidget(tracksFolder, 1);
    tracksRow->addWidget(chooseTracks);
    form->addRow(tr("Tracks folder:"), tracksRow);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(intro);
    layout->addLayout(form);
    layout->addStretch(1);
    layout->addWidget(buttons);
    if (!path.isEmpty() && track.isEmpty())
        track = geo::GpxTrack::load(path, &loadError);
    refresh();
    // Wrapped labels don't tell a layout their height until they have a width.
    dialog.setMinimumWidth(680);
    dialog.resize(680, std::max(380, layout->totalHeightForWidth(680)));
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_session.setGpx(path, track.hasTimes() ? offset() : 0);
    m_app.settings().setGpxTracksFolder(QDir::fromNativeSeparators(tracksFolder->text().trimmed()));
    m_track = track;
    updateGpxButton();
    updateStages();
    if (path.isEmpty())
        emit statusMessage(tr("No GPX track for this folder."), 5000);
    else
        emit statusMessage(tr("GPX track: %1. Select photos, right-click → Create Geotag from GPX.")
                               .arg(QFileInfo(path).fileName()), 8000);
}

void OrganiseView::geotagFromGpx()
{
    QList<int> rows;
    for (const QModelIndex &i : m_list->selectionModel()->selectedIndexes())
        rows << i.row();
    geotagRows(rows, tr("Create Geotag from GPX"));
}

void OrganiseView::geotagRows(QList<int> rows, const QString &title)
{
    std::sort(rows.begin(), rows.end());
    if (rows.isEmpty())
        return;
    if (!m_track.hasTimes()) {
        QMessageBox::information(this, title,
                                 m_session.gpxPath().isEmpty()
                                     ? tr("Choose this folder's GPS track first, with GPX Track… in the Locate stage.")
                                     : tr("%1 couldn't be read, or has no times in it. Choose another with GPX Track… in the Locate stage.")
                                           .arg(QFileInfo(m_session.gpxPath()).fileName()));
        return;
    }
    const int offset = m_session.gpxOffsetSeconds();
    struct Found
    {
        int row;
        geo::GpxTrack::Match match;
    };
    QList<Found> found;
    int tooFar = 0, located = 0, fileDated = 0;
    for (int r : std::as_const(rows)) {
        const organise::Item &it = m_session.items().at(r);
        const std::optional<geo::GpxTrack::Match> match =
            it.taken.isValid() ? m_track.positionAt(it.taken.addSecs(offset).toUTC()) : std::nullopt;
        if (!match) {
            ++tooFar;
            continue;
        }
        found << Found{r, *match};
        located += it.hasGps() ? 1 : 0;
        fileDated += it.takenFromExif ? 0 : 1;
    }
    const QLocale locale;
    const QString stamp = QStringLiteral("d MMM yyyy HH:mm:ss");
    if (found.isEmpty()) {
        const organise::Item &a = m_session.items().at(rows.first());
        const organise::Item &b = m_session.items().at(rows.last());
        QMessageBox::warning(
            this, title,
            tr("No location was set: the track has no point within 5 minutes of %n selected photo(s).\n\n"
               "Photos: %1 to %2\nTrack: %3 to %4\n\n"
               "If these are the same outing, the camera's clock or time zone was different: set the "
               "Camera clock correction in GPX Track….", nullptr, int(rows.size()))
                .arg(locale.toString(a.taken.addSecs(offset), stamp), locale.toString(b.taken.addSecs(offset), stamp),
                     locale.toString(m_track.start().toLocalTime(), stamp),
                     locale.toString(m_track.end().toLocalTime(), stamp)));
        return;
    }
    bool replace = true;
    if (located > 0) {
        QMessageBox box(QMessageBox::Question, title,
                        tr("%n of the selected photos already have a location.", nullptr, located),
                        QMessageBox::NoButton, this);
        box.setInformativeText(tr("Replace it with the position from the track, or keep theirs and set only the others?"));
        QPushButton *replaceButton = box.addButton(tr("Replace"), QMessageBox::AcceptRole);
        QPushButton *keepButton = box.addButton(tr("Keep Theirs"), QMessageBox::NoRole);
        box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(keepButton);
        box.exec();
        if (box.clickedButton() != replaceButton && box.clickedButton() != keepButton)
            return;
        replace = box.clickedButton() == replaceButton;
    }
    const auto rawMode = geo::GeotagWriter::rawMode(m_app.settings().geotagWriteIntoRaw(),
                                                    m_app.settings().geotagRawSidecar());
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QStringList failures;
    int set = 0, kept = 0;
    for (const Found &f : std::as_const(found)) {
        if (m_session.items().at(f.row).hasGps() && !replace) {
            ++kept;
            continue;
        }
        const geo::GeotagWriter::Result result =
            m_session.setLocation(f.row, f.match.latitude, f.match.longitude, rawMode);
        failures << result.failures;
        ++set;
        m_model->runChanged(f.row);
    }
    QApplication::restoreOverrideCursor();
    if (!failures.isEmpty())
        QMessageBox::warning(this, title,
                             tr("The location couldn't be written into %n file(s):\n\n%1", nullptr,
                                int(failures.size()))
                                 .arg(failures.mid(0, 10).join(QLatin1Char('\n'))));
    QStringList parts{tr("Set the location of %n photo(s) from the GPX track.", nullptr, set)};
    if (tooFar > 0)
        parts << tr("%n photo(s) taken more than 5 minutes from any track point were left.", nullptr, tooFar);
    if (kept > 0)
        parts << tr("%n photo(s) kept the location they had.", nullptr, kept);
    if (fileDated > 0)
        parts << tr("%n photo(s) had no date taken, so the file's date was used.", nullptr, fileDated);
    emit statusMessage(parts.join(QLatin1Char(' ')), 10000);
    updatePreview();
    updateStages();
    m_placeScan->start();
}

void OrganiseView::removeLocation()
{
    QList<int> rows;
    for (const QModelIndex &i : m_list->selectionModel()->selectedIndexes()) {
        if (m_session.items().at(i.row()).hasGps())
            rows << i.row();
    }
    std::sort(rows.begin(), rows.end());
    if (rows.isEmpty())
        return;
    QMessageBox box(QMessageBox::Question, tr("Remove Location"),
                    tr("Remove the location from %n photo(s)?", nullptr, int(rows.size())), QMessageBox::NoButton, this);
    box.setInformativeText(tr("The GPS position is taken out of the files (a JPEG's own data, and a RAW's "
                              ".xmp sidecar). It can't be undone here: a location the camera or phone "
                              "recorded is gone for good, though one you set can be set again."));
    QPushButton *removeButton = box.addButton(tr("Remove Location"), QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() != removeButton)
        return;
    const bool intoRaw = m_app.settings().geotagWriteIntoRaw();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QStringList failures;
    int removed = 0;
    for (int r : std::as_const(rows)) {
        failures << m_session.clearLocation(r, intoRaw).failures;
        removed += m_session.items().at(r).hasGps() ? 0 : 1;
        m_model->runChanged(r);
    }
    QApplication::restoreOverrideCursor();
    if (!failures.isEmpty())
        QMessageBox::warning(this, tr("Remove Location"),
                             tr("The location couldn't be removed from %n file(s):\n\n%1", nullptr,
                                int(failures.size()))
                                 .arg(failures.mid(0, 10).join(QLatin1Char('\n'))));
    emit statusMessage(tr("Removed the location from %n photo(s).", nullptr, removed), 6000);
    updatePreview();
    updateStages();
    m_placeScan->start();
}

void OrganiseView::updateBursts()
{
    m_bursts = m_session.bursts();
    m_model->burstPosition.clear();
    for (const organise::Burst &b : std::as_const(m_bursts)) {
        for (int i = b.first; i <= b.last; ++i)
            m_model->burstPosition.insert(i, i == b.first ? BurstFirst : i == b.last ? BurstLast : BurstMiddle);
    }
    // The sharpest of each burst whose photos are all scored.
    m_model->sharpest.clear();
    for (const organise::Burst &b : std::as_const(m_bursts)) {
        int best = -1;
        double bestScore = -1;
        bool all = true;
        for (int i = b.first; i <= b.last; ++i) {
            const auto it = m_sharpness.constFind(m_session.items().at(i).previewPath);
            if (it == m_sharpness.cend()) {
                all = false;
                break;
            }
            if (*it > bestScore) {
                bestScore = *it;
                best = i;
            }
        }
        if (all && best >= 0 && bestScore > 0)
            m_model->sharpest.insert(best);
    }
    m_model->allChanged();
    updateInspector();   // a burst, or the sharpest of one
    scoreSharpness();
}

void OrganiseView::scoreSharpness()
{
    if (m_scoring)
        return;
    QStringList paths;
    for (const organise::Burst &b : std::as_const(m_bursts)) {
        for (int i = b.first; i <= b.last; ++i) {
            const QString &path = m_session.items().at(i).previewPath;
            if (!m_sharpness.contains(path) && !paths.contains(path))
                paths << path;
        }
    }
    if (paths.isEmpty())
        return;
    // A chunk at a time, so a big folder's first bursts are marked soon.
    paths = paths.mid(0, 24);
    m_scoring = true;
    const int generation = m_loadGeneration;
    auto *watcher = new QFutureWatcher<QList<QPair<QString, double>>>(this);
    connect(watcher, &QFutureWatcher<QList<QPair<QString, double>>>::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        m_scoring = false;
        for (const auto &[path, score] : watcher->result())
            m_sharpness.insert(path, score);
        if (generation == m_loadGeneration)
            updateBursts();   // marks the sharpest, and scores the next chunk
    });
    watcher->setFuture(QtConcurrent::run([paths] {
        QList<QPair<QString, double>> out;
        for (const QString &path : paths)
            out.append({path, organise::sharpnessOfFile(path).value_or(0.0)});   // unreadable: never the sharpest
        return out;
    }));
}

QList<int> OrganiseView::compareCandidates() const
{
    QList<int> rows;
    for (const QModelIndex &i : m_list->selectionModel()->selectedIndexes())
        rows << i.row();
    std::sort(rows.begin(), rows.end());
    if (rows.size() >= 2)
        return rows.mid(0, 4);
    // One photo: its burst, up to four round it.
    const int row = rows.isEmpty() ? m_list->currentIndex().row() : rows.first();
    for (const organise::Burst &b : m_bursts) {
        if (!b.contains(row))
            continue;
        const int first = std::clamp(row - 1, b.first, std::max(b.first, b.last - 3));
        QList<int> out;
        for (int i = first; i <= std::min(b.last, first + 3); ++i)
            out << i;
        return out;
    }
    return {};
}

void OrganiseView::compare()
{
    const QList<int> rows = compareCandidates();
    if (rows.size() < 2) {
        emit statusMessage(tr("Select two to four photos to compare (or one in a burst)."), 5000);
        return;
    }
    compareRows(rows);
}

void OrganiseView::compareRows(const QList<int> &rows)
{
    if (m_compare)
        m_compare->close();
    QVector<ImageViewer::Item> items;
    for (int r : rows)
        items << viewerItem(r);
    auto *viewer = new CompareViewer(items, rows, window());
    m_compare = viewer;
    auto refresh = [this, viewer](int row) {
        viewer->updateItem(row, viewerItem(row), m_model->sharpest.contains(row) ? tr("sharpest of the burst") : QString());
    };
    for (int r : rows)
        refresh(r);
    connect(viewer, &CompareViewer::rejectToggleRequested, this, [this, refresh](int row, bool reject) {
        if (row < 0 || row >= m_session.count())
            return;
        m_session.setRejected(row, reject);
        changed(row);
        refresh(row);
    });
    connect(viewer, &CompareViewer::bestToggleRequested, this, [this, refresh](int row, bool best) {
        if (row < 0 || row >= m_session.count())
            return;
        m_session.setBest(row, best);
        changed(row);
        refresh(row);
    });
    connect(viewer, &CompareViewer::nameRequested, this, [this, viewer, refresh](int row) {
        if (nameAt(row, false, viewer))
            refresh(row);
    });
    viewer->show();
    viewer->raise();
    viewer->activateWindow();
}

void OrganiseView::rejectRestOfBurst(int row)
{
    for (const organise::Burst &b : std::as_const(m_bursts)) {
        if (!b.contains(row))
            continue;
        int rejected = 0;
        for (int i = b.first; i <= b.last; ++i) {
            if (i == row || m_session.isRejected(i))
                continue;
            m_session.setRejected(i, true);
            ++rejected;
        }
        m_session.setRejected(row, false);
        changed(b.first);
        emit statusMessage(tr("Kept %1; rejected %n other photo(s) of the burst.", nullptr, rejected)
                               .arg(m_session.items().at(row).baseName),
                           5000);
        return;
    }
}

void OrganiseView::toggleUnsure(int row)
{
    if (row < 0 || row >= m_session.count() || m_session.runName(row).isEmpty())
        return;
    m_session.setUnsure(row, !m_session.isUnsure(row));
    changed(m_session.runStart(row));
}

void OrganiseView::goToNextUnsure()
{
    const int next = m_session.nextUnsure(m_list->currentIndex().row());
    if (next < 0) {
        emit statusMessage(tr("No names are marked not sure."), 4000);
        return;
    }
    m_list->setCurrentIndex(m_model->index(next));
    m_list->scrollTo(m_model->index(next), QAbstractItemView::PositionAtCenter);
}

void OrganiseView::editNotes(int row)
{
    if (row < 0 || row >= m_session.count() || m_session.runName(row).isEmpty()) {
        emit statusMessage(tr("Name the photo first: notes go with its run."), 4000);
        return;
    }
    organise::RunNotes notes = m_session.notesAt(row);
    QHash<QString, QString> values{{QStringLiteral("sex"), notes.sex},
                                   {QStringLiteral("lifeStage"), notes.lifeStage},
                                   {QStringLiteral("alive"), notes.alive},
                                   {QStringLiteral("flowers"), notes.flowers}};
    if (!editAnnotations(this, tr("Notes for \u201c%1\u201d").arg(m_session.runName(row)),
                         tr("For every photo of this run. Written into the photos when they're organised, and "
                            "offered as annotations when they're uploaded to iNaturalist."),
                         values, &notes.text))
        return;
    notes.sex = values.value(QStringLiteral("sex"));
    notes.lifeStage = values.value(QStringLiteral("lifeStage"));
    notes.alive = values.value(QStringLiteral("alive"));
    notes.flowers = values.value(QStringLiteral("flowers"));
    m_session.setNotes(row, notes);
    changed(m_session.runStart(row));
}

QList<int> OrganiseView::rowsOnTrackWithoutLocation() const
{
    QList<int> rows;
    if (!m_track.hasTimes())
        return rows;
    const int offset = m_session.gpxOffsetSeconds();
    for (int i = 0; i < m_session.count(); ++i) {
        const organise::Item &it = m_session.items().at(i);
        if (!it.hasGps() && it.taken.isValid() && m_track.positionAt(it.taken.addSecs(offset).toUTC()))
            rows << i;
    }
    return rows;
}

bool OrganiseView::folderInLibrary() const
{
    const QString folder = QDir::cleanPath(m_session.folder());
    if (m_session.folder().isEmpty())
        return false;
    for (const QString &root : m_app.settings().watchedRoots()) {
        const QString r = QDir::cleanPath(root);
        if (folder == r || folder.startsWith(r + QLatin1Char('/')))
            return true;
    }
    return false;
}

organise::StageFacts OrganiseView::stageFacts() const
{
    organise::StageFacts facts;
    const QString folder = m_session.folder();
    facts.organisedHere = m_organisedHere;
    facts.awaiting = !folder.isEmpty() && scan::FileScanner::isAwaitingOrganise(folder);
    facts.inLibrary = folderInLibrary();
    return facts;
}

organise::StageReport OrganiseView::updateStages(const organise::OrganisePlan *plan)
{
    const organise::OrganisePlan worked = plan ? organise::OrganisePlan{} : m_session.plan();
    const organise::OrganisePlan &p = plan ? *plan : worked;
    const QList<int> onTrack = rowsOnTrackWithoutLocation();
    organise::StageFacts facts = stageFacts();
    facts.onTrackWithoutLocation = int(onTrack.size());
    const organise::StageReport report = organise::stagesFor(m_session, facts, p);
    m_stepper->setReport(report);
    updateLocatePage(onTrack);
    updateOrganisePage(p);
    updateLibraryPage(facts);
    return report;
}

void OrganiseView::showStage(organise::Stage stage)
{
    m_stepper->setStage(stage);
    // Only the page showing asks for room (a hidden one Ignored is skipped).
    for (int i = 0; i < m_stagePages->count(); ++i) {
        const QSizePolicy::Policy policy = i == int(stage) ? QSizePolicy::Preferred : QSizePolicy::Ignored;
        m_stagePages->widget(i)->setSizePolicy(policy, policy);
    }
    m_stagePages->setCurrentIndex(int(stage));
    m_stagePages->updateGeometry();
    m_keyChips->setKeys(keysFor(stage, m_advanced));
}

QList<KeySection> OrganiseView::keySections() const
{
    return organiseKeySections(m_advanced)
           + QList<KeySection>{{tr("In Compare Side by Side"), CompareViewer::keys()}};
}

void OrganiseView::showKeys()
{
    if (isSignalConnected(QMetaMethod::fromSignal(&OrganiseView::keysRequested))) {
        emit keysRequested();
        return;
    }
    if (!m_keys) {
        m_keys = new KeysDialog(keySections() + QList<KeySection>{{tr("In the full-size viewer"), ImageViewer::keys()}},
                                this);
        m_keys->setAttribute(Qt::WA_DeleteOnClose);
    }
    m_keys->show();
    m_keys->raise();
}

void OrganiseView::updateBodyPage()
{
    const bool welcome = m_session.folder().isEmpty() && !m_loading;
    if (welcome)
        updateWelcome();
    m_bodyStack->setCurrentIndex(welcome ? 1 : 0);
    m_stepper->setVisible(!welcome);
    m_stageRow->setVisible(!welcome);
    m_filmstripButton->setEnabled(!welcome);
    m_gridButton->setEnabled(!welcome);
}

void OrganiseView::updateWelcome()
{
    // The recent folders, each its name over where it is; a click opens it.
    delete m_recentBox->layout();
    qDeleteAll(m_recentBox->findChildren<QWidget *>(Qt::FindDirectChildrenOnly));
    const QStringList recent = m_app.settings().organiseRecentFolders();
    auto *list = new QVBoxLayout(m_recentBox);
    list->setContentsMargins(0, 8, 0, 0);
    list->setSpacing(2);
    if (recent.isEmpty())
        return;
    auto *heading = new QLabel(tr("Recent folders"), m_recentBox);
    heading->setProperty("inspectorHeading", true);
    list->addWidget(heading);
    for (const QString &path : recent) {
        const QFileInfo info(path);
        auto *b = new QPushButton(QStringLiteral("%1\n%2").arg(info.fileName(),
                                                                QDir::toNativeSeparators(info.absolutePath()))
                                      .replace(QLatin1Char('&'), QStringLiteral("&&")),
                                  m_recentBox);
        b->setProperty("recentFolder", true);   // views.qss: a row, not a button
        b->setFlat(true);
        b->setAutoDefault(false);
        b->setToolTip(QDir::toNativeSeparators(path));
        b->setCursor(Qt::PointingHandCursor);
        connect(b, &QPushButton::clicked, this, [this, path] { openFolder(path); });
        list->addWidget(b);
    }
}

void OrganiseView::updateInspector()
{
    InspectorPhoto p;
    const int row = m_list->currentIndex().row();
    if (row >= 0 && row < m_session.count()) {
        const organise::Item &it = m_session.items().at(row);
        p.valid = true;
        p.selected = std::max(1, int(m_list->selectionModel()->selectedIndexes().size()));
        p.fileName = it.baseName;
        p.kinds = it.kinds.join(QLatin1Char('+'));
        p.taken = it.taken;
        p.takenFromExif = it.takenFromExif;
        p.runName = m_session.runName(row);
        p.namedHere = !m_session.nameAt(row).isEmpty();
        p.unsure = m_session.isUnsure(row);
        p.notes = m_session.notesAt(row).isEmpty() ? QString() : m_session.notesAt(row).summary();
        p.place = m_model->places.value(placeKey(it));   // when it's been looked up
        p.latitude = it.latitude;
        p.longitude = it.longitude;
        p.rejected = m_session.isRejected(row);
        p.best = m_session.isBest(row);
        p.namingEnd = m_session.isNamingEndAt(row);
        p.inBurst = m_model->burstPosition.contains(row);
        p.sharpest = m_model->sharpest.contains(row);
    }
    m_inspector->setPhoto(p);
}

void OrganiseView::runInspectorAction(int action)
{
    // Just what the key does.
    using Action = OrganiseInspector::Action;
    const int row = m_list->currentIndex().row();
    switch (Action(action)) {
    case Action::Name:
        nameAt(row);
        break;
    case Action::Identify:
        if (m_advanced)
            nameAt(row, true);
        break;
    case Action::Reject:
        // R for the photo in focus (and on to the next); Delete for a selection.
        if (m_list->selectionModel()->selectedIndexes().size() > 1)
            toggleRejected();
        else if (row >= 0)
            toggleRejected(row);
        break;
    case Action::Best:
        toggleBest();
        break;
    case Action::EndOfRun:
        toggleNamingEnd(row);
        break;
    case Action::NotSure:
        toggleUnsure(row);
        break;
    case Action::SetLocation:
        setLocationOnMap();
        break;
    case Action::Notes:
        editNotes(row);
        break;
    case Action::FullSize:
        showFullSize(row);
        break;
    }
    m_list->setFocus();   // so the next key goes to the photos
}

void OrganiseView::updateLocatePage(const QList<int> &onTrack)
{
    // Geotag on arrival: the photos that have no location but fall on the track.
    auto *note = static_cast<NoteLabel *>(m_locateNote);
    m_geotagTrackButton->setVisible(!onTrack.isEmpty());
    if (m_session.folder().isEmpty() || m_session.count() == 0) {
        note->setNote(QString());
        return;
    }
    if (!onTrack.isEmpty()) {
        const QString track = QFileInfo(m_session.gpxPath()).fileName();
        note->setNote(tr("%n photo(s) without a location were taken while your GPS track (%1) was recording.",
                         nullptr, int(onTrack.size()))
                          .arg(m_session.gpxChosen() || QFileInfo(m_session.gpxPath()).absolutePath() == m_session.folder()
                                   ? track
                                   : tr("%1, from your tracks folder").arg(track)),
                      tr("Each gets the position the track recorded at the time it was taken, written as Create "
                         "Geotag from GPX writes it. Photos more than 5 minutes from any track point aren't counted."));
        m_geotagTrackButton->setText(tr("Geotag %n from the Track", nullptr, int(onTrack.size())));
        return;
    }
    int without = 0;
    for (int i = 0; i < m_session.count(); ++i)
        without += !m_session.isRejected(i) && !m_session.items().at(i).hasGps() ? 1 : 0;
    note->setNote(
        without == 0        ? tr("Every photo kept has a location.")
        : m_track.hasTimes() ? tr("%n photo(s) without a location, none of them on the track: select them and "
                                  "press G to place them on a map.", nullptr, without)
                             : tr("%n photo(s) without a location: select them and press G to place them on a map, "
                                  "or choose the GPS track recorded that day.", nullptr, without));
}

void OrganiseView::updateOrganisePage(const organise::OrganisePlan &plan)
{
    auto *note = static_cast<NoteLabel *>(m_organiseNote);
    if (m_session.folder().isEmpty()) {
        note->setNote(QString());
        return;
    }
    if (!plan.folders.isEmpty() || !plan.rejects.isEmpty()) {
        const int moving = plan.photos() + int(plan.rejects.size());
        const int folders = int(plan.folders.size()) + (plan.rejects.isEmpty() ? 0 : 1);
        QString text = tr("Organise into Folders moves %Ln photo(s) into %1 folder(s) here.", nullptr, moving)
                           .arg(folders);
        if (plan.unnamed > 0)
            text += QStringLiteral(" ") + tr("%Ln before the first name stay where they are.", nullptr, plan.unnamed);
        note->setNote(text);
    } else {
        note->setNote(m_organisedHere ? tr("Organised. Undo Organise puts it all back.")
                                                : tr("Name the photos first: each named run goes into a folder "
                                                     "of its name."));
    }
}

void OrganiseView::updateLibraryPage(const organise::StageFacts &facts)
{
    // "Not in the library until organised", for an imported folder in the library.
    auto *note = static_cast<NoteLabel *>(m_libraryNote);
    const bool waiting = facts.awaiting && facts.inLibrary;
    m_addToLibraryButton->setVisible(waiting);
    if (m_session.folder().isEmpty())
        note->setNote(QString());
    else if (waiting)
        note->setNote(tr("Imported from a card: these photos join the library when you organise them, "
                                  "so they're only catalogued once."));
    else if (facts.inLibrary)
        note->setNote(tr("This folder is in the library: what's organised here is catalogued, and "
                                  "matched by the names given."));
    else
        note->setNote(tr("This folder isn't inside one of the library's folders, so organising it doesn't "
                                  "add it to the library. Library → Manage Library Folders adds one."));
}

void OrganiseView::findTrackInTracksFolder()
{
    const QString tracksFolder = m_app.settings().gpxTracksFolder();
    if (tracksFolder.isEmpty() || m_session.gpxChosen() || m_session.count() == 0)
        return;
    // The photos' times, then every track there read on a worker; the one
    // that covers the most of them wins.
    QList<QDateTime> times;
    const int offset = m_session.gpxOffsetSeconds();
    for (const organise::Item &it : m_session.items()) {
        if (it.taken.isValid())
            times << it.taken.addSecs(offset).toUTC();
    }
    if (times.isEmpty())
        return;
    const int generation = m_loadGeneration;
    struct Best
    {
        QString path;
        geo::GpxTrack track;
    };
    auto *watcher = new QFutureWatcher<Best>(this);
    connect(watcher, &QFutureWatcher<Best>::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        if (generation != m_loadGeneration || m_session.gpxChosen() || !m_session.gpxPath().isEmpty())
            return;
        Best best = watcher->result();
        if (best.path.isEmpty())
            return;
        m_session.useFoundGpx(best.path);
        m_track = best.track;
        updateGpxButton();
        const organise::StageReport report = updateStages();
        if (m_stageAuto)
            showStage(report.firstUnfinished);
    });
    watcher->setFuture(QtConcurrent::run([tracksFolder, times] {
        Best best;
        int bestCount = 0;
        const QDateTime first = *std::min_element(times.cbegin(), times.cend());
        const QDateTime last = *std::max_element(times.cbegin(), times.cend());
        QDirIterator it(tracksFolder, {QStringLiteral("*.gpx"), QStringLiteral("*.GPX")}, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            geo::GpxTrack track = geo::GpxTrack::load(path);
            if (!track.hasTimes() || track.end().addSecs(geo::GpxTrack::kMaxGapSeconds) < first
                || track.start().addSecs(-geo::GpxTrack::kMaxGapSeconds) > last)
                continue;
            int count = 0;
            for (const QDateTime &t : times)
                count += track.positionAt(t) ? 1 : 0;
            if (count > bestCount) {
                bestCount = count;
                best = Best{path, std::move(track)};
            }
        }
        return best;
    }));
}

void OrganiseView::importFromCard()
{
    if (m_cardJob->isRunning()) {
        const QString text = m_cardJob->total() > 0
                                 ? tr("An import from a card is running: %L1 of %L2 files copied.")
                                       .arg(m_cardJob->done())
                                       .arg(m_cardJob->total())
                                 : tr("An import from a card is running.");
        QMessageBox box(QMessageBox::Information, tr("Import from Card"), text, QMessageBox::NoButton, this);
        box.setInformativeText(tr("Stop it to import another; what's copied so far stays, and importing again "
                                  "carries on from there."));
        QPushButton *stop = box.addButton(tr("Stop the Import"), QMessageBox::DestructiveRole);
        box.addButton(tr("Let It Run"), QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() == stop)
            m_cardJob->stop();
        return;
    }
    CardImportDialog dialog(m_app, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const CardImportJob::Request request = dialog.request();
    // Its day folders aren't catalogued until they're organised: nothing to
    // rescan while it writes there.
    m_app.libraryWatcher().ignoreUnder(request.destination);
    m_cardJob->start(request);
}

void OrganiseView::cardImportDone(const organise::CardImporter::Result &result)
{
    m_app.libraryWatcher().stopIgnoring(m_cardJob->request().destination);
    // Ready to review: opened here when nothing else is being organised.
    const bool opened = !result.folders.isEmpty() && m_session.folder().isEmpty();
    if (opened)
        openFolder(result.folders.first());
    emit cardImportFinished(result, opened);
}

void OrganiseView::showFullSize(int row)
{
    if (row < 0 || row >= m_session.count())
        return;
    QVector<ImageViewer::Item> items;
    for (int i = 0; i < m_session.count(); ++i)
        items << viewerItem(i);
    if (!m_viewer) {
        m_viewer = new ImageViewer(window());
        // R in the viewer: reject it here too, and keep the filmstrip on it.
        connect(m_viewer, &ImageViewer::rejectToggleRequested, this, [this](int i, bool reject) {
            if (i < 0 || i >= m_session.count())
                return;
            m_session.setRejected(i, reject);
            changed(i);
            m_viewer->updateItem(i, viewerItem(i));
            const QModelIndex at = m_model->index(i);
            m_list->setCurrentIndex(at);
            m_list->scrollTo(at);
        });
        // I in the viewer: a suggestion picked names the photo, as the Name popup does.
        auto *panel = new IdentifyPanel(m_app);
        panel->setNamesPhotos(true);
        m_viewer->setIdentifyPanel(panel);
        connect(m_viewer, &ImageViewer::taxonChosen, this, [this](int i, const taxonomy::Taxon &taxon) {
            if (i < 0 || i >= m_session.count())
                return;
            m_session.setName(i, IdentifyPanel::photoName(m_app, taxon));
            changed(i);
            refreshViewer(i);
        });
        // N in the viewer: the Name popup, over it.
        connect(m_viewer, &ImageViewer::nameRequested, this, [this](int i) {
            if (nameAt(i, false, m_viewer))
                refreshViewer(i);
        });
        // Set Location... (or L) in the viewer: Set Location on Map for that photo.
        connect(m_viewer, &ImageViewer::setLocationRequested, this, [this](int i) {
            if (i < 0 || i >= m_session.count())
                return;
            m_list->selectionModel()->setCurrentIndex(m_model->index(i), QItemSelectionModel::ClearAndSelect);
            setLocationOnMap();
            refreshViewer(i);
        });
    }
    m_viewer->show();
    m_viewer->raise();
    m_viewer->activateWindow();
    m_viewer->setItems(items, row);
}

void OrganiseView::contextMenuAt(const QPoint &pos)
{
    const QModelIndex index = m_list->indexAt(pos);
    if (!index.isValid())
        return;
    if (!m_list->selectionModel()->isSelected(index))
        m_list->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
    else
        m_list->setCurrentIndex(index);
    const int row = index.row();
    QMenu menu(this);
    menu.addAction(m_session.nameAt(row).isEmpty() ? tr("Name This Photo…") : tr("Rename…"), this,
                   [this, row] { nameAt(row); });
    if (m_advanced) {
        QAction *identify = menu.addAction(tr("Identify with iNaturalist…"), this, [this, row] { nameAt(row, true); });
        identify->setShortcut(Qt::Key_I);
        identify->setToolTip(tr("Name it from iNaturalist's computer vision suggestions."));
    }
    // The names given so far this session, most recent first: one click (or
    // its number) names this photo.
    const QStringList recent = m_session.recentNames().mid(0, 15);
    if (!recent.isEmpty()) {
        QMenu *nameAs = menu.addMenu(tr("Name As"));
        const QString current = m_session.runName(row);
        for (int i = 0; i < recent.size(); ++i) {
            const QString &name = recent.at(i);
            // "&1 Scarlet Robin": the number picks it; a name's own '&' stays one.
            const QString label = (i < 9 ? QStringLiteral("&%1  ").arg(i + 1) : QStringLiteral("    "))
                                  + QString(name).replace(QLatin1Char('&'), QStringLiteral("&&"));
            QAction *a = nameAs->addAction(label, this, [this, row, name] {
                m_session.setName(row, name);
                changed(row);
            });
            a->setCheckable(true);
            a->setChecked(name == current);
        }
    }
    if (!m_session.nameAt(row).isEmpty())
        menu.addAction(tr("Clear Name"), this, [this, row] {
            m_session.setName(row, QString());
            changed(row);
        });
    menu.addAction(m_session.isRejected(row) ? tr("Not a Reject") : tr("Reject"), this,
                   [this, row] { toggleRejected(row); });
    QAction *best = menu.addAction(tr("Best Shot"), this, [this] { toggleBest(); });
    best->setCheckable(true);
    best->setChecked(m_session.isBest(row));
    best->setShortcut(Qt::Key_B);
    best->setToolTip(tr("Rated 5 stars when organised, so the library takes it as a Best Shot "
                        "of its species when you add it."));
    // Named for the taxon it closes, so it's clear the mark goes on its LAST
    // photo (not on the first photo of the next one).
    const QString taxon = m_session.runName(row);
    QAction *last = menu.addAction(
        m_session.isNamingEndAt(row)
            ? tr("Not the Last Photo of \u201c%1\u201d").arg(taxon)
            : taxon.isEmpty() ? tr("Mark as Last Photo of Its Taxon")
                              : tr("Mark as Last Photo of \u201c%1\u201d").arg(taxon),
        this, [this, row] { toggleNamingEnd(row); });
    last->setEnabled(!taxon.isEmpty() || m_session.isNamingEndAt(row));
    last->setShortcut(Qt::Key_E);
    last->setToolTip(tr("This photo keeps the name; the photos after it are left unnamed until "
                        "you name the next taxon."));
    if (!taxon.isEmpty()) {
        QAction *unsure = menu.addAction(tr("Not Sure of \u201c%1\u201d").arg(taxon), this, [this, row] { toggleUnsure(row); });
        unsure->setCheckable(true);
        unsure->setChecked(m_session.isUnsure(row));
        unsure->setShortcut(Qt::Key_U);
        unsure->setToolTip(tr("Mark the name as uncertain, to come back to (Shift+U goes to the next one). When "
                              "organising, such runs can go into \u201ccf.\u201d folders."));
        QAction *notes = menu.addAction(m_session.notesAt(row).isEmpty() ? tr("Notes for This Run…")
                                                                         : tr("Notes for This Run (%1)…")
                                                                               .arg(m_session.notesAt(row).summary()),
                                        this, [this, row] { editNotes(row); });
        notes->setShortcut(Qt::Key_T);
        notes->setToolTip(tr("Sex, life stage, alive or dead, flowers or fruit, and anything else: written into "
                             "the photos when they're organised, and offered when uploading to iNaturalist."));
    }
    if (m_session.unsureCount() > 0) {
        QAction *next = menu.addAction(tr("Go to the Next Not Sure"), this, [this] { goToNextUnsure(); });
        next->setShortcut(Qt::SHIFT | Qt::Key_U);
    }
    menu.addSeparator();
    const QList<int> comparing = compareCandidates();
    QAction *compareAction = menu.addAction(m_list->selectionModel()->selectedIndexes().size() > 1
                                                ? tr("Compare Side by Side")
                                                : tr("Compare Its Burst Side by Side"),
                                            this, [this] { compare(); });
    compareAction->setShortcut(Qt::Key_C);
    compareAction->setEnabled(comparing.size() >= 2);
    compareAction->setToolTip(tr("Two to four photos at once, zoomed and panned together, to choose the sharpest."));
    const auto inBurst = std::find_if(m_bursts.cbegin(), m_bursts.cend(),
                                      [row](const organise::Burst &b) { return b.contains(row); });
    if (inBurst != m_bursts.cend())
        menu.addAction(tr("Keep This, Reject the Rest of the Burst (%n more)", nullptr, inBurst->size() - 1), this,
                       [this, row] { rejectRestOfBurst(row); });
    menu.addSeparator();
    QAction *locate = menu.addAction(tr("Set Location on Map…"), this, [this] { setLocationOnMap(); });
    locate->setShortcut(Qt::Key_G);
    locate->setToolTip(tr("Put a pin on a map where the selected photos were taken, or move it: "
                          "written into the JPEG, and an .xmp sidecar beside a RAW."));
    QAction *fromTrack = menu.addAction(tr("Create Geotag from GPX"), this, [this] { geotagFromGpx(); });
    fromTrack->setShortcut(Qt::SHIFT | Qt::Key_G);
    fromTrack->setEnabled(m_track.hasTimes());
    fromTrack->setToolTip(m_track.hasTimes()
                              ? tr("Give the selected photos the position the GPS track (%1) recorded at "
                                   "the time each was taken.").arg(QFileInfo(m_session.gpxPath()).fileName())
                              : tr("Choose the folder's GPS track first, with GPX Track… in the Locate stage."));
    bool anyLocated = false;
    for (const QModelIndex &i : m_list->selectionModel()->selectedIndexes())
        anyLocated = anyLocated || m_session.items().at(i.row()).hasGps();
    QAction *unlocate = menu.addAction(tr("Remove Location…"), this, [this] { removeLocation(); });
    unlocate->setEnabled(anyLocated);
    unlocate->setToolTip(tr("Take the location (the GEO mark) off the selected photos: out of the JPEG's "
                            "GPS data and a RAW's .xmp sidecar."));
    menu.setToolTipsVisible(true);
    menu.addSeparator();
    menu.addAction(tr("View Full Size"), this, [this, row] { showFullSize(row); });
    menu.addAction(tr("Show in File Manager"), this, [this] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_session.folder()));
    });
    menu.exec(m_list->viewport()->mapToGlobal(pos));
}

bool OrganiseView::eventFilter(QObject *watched, QEvent *event)
{
    // The wheel scrolls the filmstrip sideways.
    if (watched == m_list->viewport() && event->type() == QEvent::Wheel && m_filmstrip) {
        auto *wheel = static_cast<QWheelEvent *>(event);
        const QPoint d = wheel->angleDelta();
        const int delta = std::abs(d.y()) > std::abs(d.x()) ? d.y() : d.x();
        QScrollBar *bar = m_list->horizontalScrollBar();
        bar->setValue(bar->value() - delta * m_delegate->cell.width() / 240);
        return true;
    }
    if (watched == m_list && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        const int row = m_list->currentIndex().row();
        switch (key->key()) {
        case Qt::Key_N:
        case Qt::Key_Return:
        case Qt::Key_Enter:
            nameAt(row);
            return true;
        case Qt::Key_R:
            if (row >= 0)
                toggleRejected(row);
            return true;
        case Qt::Key_E:
            toggleNamingEnd(row);
            return true;
        case Qt::Key_B:
            toggleBest();
            return true;
        case Qt::Key_C:
            compare();
            return true;
        case Qt::Key_U:
            if (key->modifiers() & Qt::ShiftModifier)
                goToNextUnsure();
            else
                toggleUnsure(row);
            return true;
        case Qt::Key_T:
            editNotes(row);
            return true;
        case Qt::Key_G:
            if (key->modifiers() & Qt::ShiftModifier)
                geotagFromGpx();
            else
                setLocationOnMap();
            return true;
        case Qt::Key_I:
            if (!m_advanced)
                break;
            nameAt(row, true);
            return true;
        case Qt::Key_Delete:
            toggleRejected();
            return true;
        case Qt::Key_V:
        case Qt::Key_Space:
            showFullSize(row);
            return true;
        case Qt::Key_Question:
            showKeys();
            return true;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void OrganiseView::commit()
{
    // The last name carries on into photos not loaded yet: read them all first.
    if (m_session.pendingCount() > 0 || m_loadingMore) {
        m_commitWhenLoaded = true;
        loadMore(true);
        return;
    }
    // Names marked not sure: into "cf." folders, or as they are?
    bool markUnsure = false;
    if (m_session.unsureCount() > 0) {
        QMessageBox ask(QMessageBox::Question, tr("Organise into Folders"),
                        tr("%n name(s) are marked not sure.", nullptr, m_session.unsureCount()), QMessageBox::NoButton,
                        this);
        ask.setInformativeText(tr("Put their photos in \u201ccf.\u201d folders (\u201cPterostylis cf. nana\u201d, "
                                  "\u201ccf. Scarlet Robin\u201d), apart from any you're sure of? Or in the "
                                  "folders of the names as given?"));
        QPushButton *cf = ask.addButton(tr("Use cf. Folders"), QMessageBox::AcceptRole);
        QPushButton *asGiven = ask.addButton(tr("Use the Names as Given"), QMessageBox::NoRole);
        ask.addButton(QMessageBox::Cancel);
        ask.setDefaultButton(cf);
        ask.exec();
        if (ask.clickedButton() != cf && ask.clickedButton() != asGiven)
            return;
        markUnsure = ask.clickedButton() == cf;
    }
    const organise::OrganisePlan plan = m_session.plan(markUnsure);
    if (plan.folders.isEmpty() && plan.rejects.isEmpty())
        return;
    QStringList lines;
    for (const organise::FolderMove &f : plan.folders)
        lines << tr("%1 — %Ln photo(s)", nullptr, int(f.items.size())).arg(f.folderName);
    if (!plan.rejects.isEmpty())
        lines << tr("%1 — %Ln photo(s)", nullptr, int(plan.rejects.size()))
                     .arg(QLatin1String(organise::OrganiseSession::kRejectsFolder));
    const int bestCount = int(m_session.bestShots().size());
    const QString extrasNote =
        bestCount > 0 ? tr("%Ln best shot(s) are rated 5 stars (in the JPEG, or an .xmp sidecar "
                           "beside a RAW) so the library takes them as Best Shots. ",
                           nullptr, bestCount)
                      : QString();
    QList<int> named;   // the photos going into named folders (or renamed)
    for (const organise::FolderMove &f : plan.folders)
        named += f.items;
    const int toFind = int(placesToFind(named).size());

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Organise into Folders"));
    auto *question = new QLabel(&dialog);
    question->setWordWrap(true);
    QFont bigger = question->font();
    bigger.setBold(true);
    question->setFont(bigger);
    auto *info = new QLabel(&dialog);
    info->setWordWrap(true);
    auto *details = new QPlainTextEdit(lines.join(QLatin1Char('\n')), &dialog);
    details->setReadOnly(true);
    details->setMaximumHeight(120);
    details->hide();
    auto *showDetails = new QPushButton(tr("Show Folders…"), &dialog);
    showDetails->setAutoDefault(false);
    showDetails->setCheckable(true);
    connect(showDetails, &QPushButton::toggled, details, &QWidget::setVisible);

    // Renaming too: "Scarlet Robin - Anakie, Victoria, 2025-10-18" -- in the
    // species folders, or right here (rename only).
    auto *rename = new QCheckBox(&dialog);
    auto *inPlace = new QCheckBox(tr("Rename only — leave them in this folder (no species folders)"), &dialog);
    inPlace->setToolTip(tr("The named photos get their new names where they are; nothing is moved, and rejects "
                           "and photos before the first name are left as they are. Undo Organise puts the old "
                           "names back."));
    if (!plan.folders.isEmpty()) {
        const organise::FolderMove &first = plan.folders.first();
        const organise::Item &it = m_session.items().at(first.items.first());
        const QString known = shortPlace(m_model->places.value(placeKey(it)));
        const QString example = organise::OrganiseSession::renamedBase(
            first.folderName, it.hasGps() && known.isEmpty() ? tr("Town, State") : known, it.taken);
        rename->setText(tr("Also rename the photos, e.g. \u201c%1\u201d").arg(example));
        rename->setToolTip(tr("Named for their taxon, where they were taken (from their GPS) and "
                              "the date. RAW, JPEG and sidecar files keep their extensions; Undo "
                              "Organise puts the old names back."));
        rename->setChecked(m_app.settings().organiseRenameOnOrganise());
        inPlace->setChecked(m_app.settings().organiseRenameInPlace());
    } else {
        rename->hide();
        inPlace->hide();
    }
    auto *buttons = new QDialogButtonBox(&dialog);
    QPushButton *go = buttons->addButton(tr("Organise"), QDialogButtonBox::AcceptRole);
    buttons->addButton(QDialogButtonBox::Cancel);
    go->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    const QString folderText = QDir::toNativeSeparators(m_session.folder());
    const int moving = plan.photos() + int(plan.rejects.size());
    const int folderCount = int(plan.folders.size()) + (plan.rejects.isEmpty() ? 0 : 1);
    const auto explain = [=, this](bool) {
        // Rename only means renaming.
        if (inPlace->isChecked() && !rename->isChecked())
            rename->setChecked(true);
        const bool renameOnly = inPlace->isChecked() && !plan.folders.isEmpty();
        const bool renaming = rename->isChecked() && !plan.folders.isEmpty();
        QString text;
        if (renameOnly) {
            question->setText(tr("Rename %Ln photo(s) in %1, leaving them where they are?", nullptr, plan.photos())
                                  .arg(folderText));
            text = (plan.rejects.isEmpty() && plan.unnamed == 0
                        ? QString()
                        : tr("Rejects and photos before the first name keep their names. "))
                   + extrasNote
                   + tr("RAW, JPEG and sidecar files keep their extensions and stay together, nothing is "
                        "overwritten, and Undo Organise puts the old names back.");
            go->setText(tr("Rename"));
            showDetails->hide();
            details->hide();
        } else {
            question->setText(tr("Move %Ln photo(s) into %1 folder(s) inside %2?", nullptr, moving)
                                  .arg(folderCount)
                                  .arg(folderText));
            text = (plan.unnamed > 0 ? tr("%Ln photo(s) before the first name stay where they are. ", nullptr,
                                          plan.unnamed)
                                     : QString())
                   + extrasNote
                   + (renaming ? tr("The photos in named folders are renamed (rejects keep their names); RAW and "
                                    "JPEG and sidecar files move together, nothing is overwritten, and Undo "
                                    "Organise puts all of it back, old names too.")
                               : tr("File names are kept, RAW and JPEG and sidecar files move together, nothing is "
                                    "overwritten, and Undo Organise puts all of it back."));
            go->setText(tr("Organise"));
            showDetails->show();
        }
        if (renaming && toFind > 0)
            text += QStringLiteral("\n\n")
                    + tr("Where %Ln spot(s) are will be looked up on OpenStreetMap first "
                         "(about a second each; needs the internet).",
                         nullptr, toFind);
        info->setText(text);
    };
    connect(rename, &QCheckBox::toggled, &dialog, [=](bool on) {
        // Not renaming: not renaming only either.
        if (!on && inPlace->isChecked())
            inPlace->setChecked(false);
        explain(on);
    });
    connect(inPlace, &QCheckBox::toggled, &dialog, explain);
    explain(true);

    auto *detailsRow = new QHBoxLayout;
    detailsRow->addWidget(showDetails);
    detailsRow->addStretch(1);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(question);
    layout->addWidget(info);
    layout->addLayout(detailsRow);
    layout->addWidget(details);
    layout->addSpacing(6);
    layout->addWidget(rename);
    layout->addWidget(inPlace);
    layout->addWidget(buttons);
    dialog.setMinimumWidth(560);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const bool renaming = !plan.folders.isEmpty() && rename->isChecked();
    const bool renameOnly = renaming && inPlace->isChecked();
    if (!plan.folders.isEmpty()) {
        m_app.settings().setOrganiseRenameOnOrganise(renaming);
        m_app.settings().setOrganiseRenameInPlace(renameOnly);
    }
    if (renaming) {
        // The places first; then on, unless cancelled.
        findPlacesThen(named, [this, plan, renameOnly] { executePlan(plan, true, renameOnly); });
        return;
    }
    executePlan(plan, false);
}

QSet<QString> OrganiseView::placesToFind(const QList<int> &rows) const
{
    // Not yet known here or from the library's photos.
    geo::LocalityStore store(m_app.database().connectionName());
    QSet<QString> keys;
    for (int row : rows) {
        const organise::Item &item = m_session.items().at(row);
        const QString key = placeKey(item);
        if (!key.isEmpty() && !keys.contains(key) && !m_model->places.contains(key)
            && !m_model->unavailable.contains(key) && !store.lookup(*item.latitude, *item.longitude))
            keys.insert(key);
    }
    return keys;
}

void OrganiseView::findPlacesThen(const QList<int> &rows, std::function<void()> then)
{
    // Known from the library's photos: no need to ask.
    geo::LocalityStore store(m_app.database().connectionName());
    QList<QPair<double, double>> pending;
    QSet<QString> queued;
    for (int row : rows) {
        const organise::Item &item = m_session.items().at(row);
        const QString key = placeKey(item);
        if (key.isEmpty() || queued.contains(key) || m_model->places.contains(key)
            || m_model->unavailable.contains(key))
            continue;
        queued.insert(key);
        if (const std::optional<QString> cached = store.lookup(*item.latitude, *item.longitude)) {
            m_model->places.insert(key, *cached);
            m_model->placeChanged(key);
        } else {
            pending.append({*item.latitude, *item.longitude});
        }
    }
    if (pending.isEmpty()) {
        then();
        return;
    }

    auto *progress = new QProgressDialog(tr("Finding where the photos were taken…"), tr("Cancel"), 0,
                                         int(pending.size()), this);
    progress->setWindowTitle(tr("Organise into Folders"));
    progress->setWindowModality(Qt::WindowModal);
    progress->setMinimumDuration(0);
    progress->setValue(0);
    // One at a time (Nominatim allows a request a second), each answer
    // starting the next; Cancel (seen when the current answer comes back)
    // stops the organise with nothing moved.
    auto step = std::make_shared<std::function<void(int)>>();
    QPointer<OrganiseView> self(this);
    QPointer<QProgressDialog> dialog(progress);
    *step = [self, dialog, pending, then, step](int at) {
        if (!self || !dialog)
            return;
        if (dialog->wasCanceled()) {
            dialog->deleteLater();
            emit self->statusMessage(tr("Organise cancelled — nothing was moved."), 6000);
            return;
        }
        if (at >= pending.size()) {
            dialog->deleteLater();
            then();
            return;
        }
        dialog->setLabelText(tr("Finding where the photos were taken: %1 of %2…")
                                 .arg(at + 1)
                                 .arg(pending.size()));
        const double lat = pending.at(at).first, lon = pending.at(at).second;
        self->m_app.geocoder().reverseGeocode(lat, lon, [self, dialog, step, at, lat, lon](net::Outcome<QString> out) {
            if (!self)
                return;
            const QString key = placeKey(lat, lon);
            if (out.ok()) {
                self->m_model->places.insert(key, out.value);
                if (self->m_app.catalogueEditable())
                    geo::LocalityStore(self->m_app.database().connectionName()).upsertLocality(lat, lon, out.value);
            } else {
                self->m_model->unavailable.insert(key);
            }
            self->m_model->placeChanged(key);
            if (dialog)
                dialog->setValue(at + 1);
            (*step)(at + 1);
        });
    };
    (*step)(0);
}

void OrganiseView::executePlan(const organise::OrganisePlan &plan, bool rename, bool inPlace)
{
    // Best shots first: rated 5 stars, so the library takes them as Best
    // Shots. A new sidecar goes with its photo.
    QHash<int, QString> sidecars;
    QStringList ratingFailures;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (int i : m_session.bestShots()) {
        QString created, error;
        if (!organise::OrganiseSession::rateFiveStars(m_session.items().at(i), &created, &error))
            ratingFailures << QStringLiteral("%1: %2").arg(m_session.items().at(i).baseName, error);
        if (!created.isEmpty())
            sidecars.insert(i, created);
        m_session.refreshFileStats(i);   // still recognised after an undo
    }
    // Notes: into every photo of a run that has them, going into a folder.
    QStringList noteFailures;
    bool notesWritten = false;
    for (const organise::FolderMove &f : plan.folders) {
        for (int i : f.items) {
            const organise::RunNotes notes = m_session.notesAt(i);
            if (notes.isEmpty())
                continue;
            QString created, error;
            if (!organise::OrganiseSession::writeNotes(m_session.items().at(i), notes, &created, &error))
                noteFailures << QStringLiteral("%1: %2").arg(m_session.items().at(i).baseName, error);
            if (!created.isEmpty() && !sidecars.contains(i))
                sidecars.insert(i, created);
            m_session.refreshFileStats(i);
            notesWritten = true;
        }
    }
    QApplication::restoreOverrideCursor();
    if (!m_session.bestShots().isEmpty() || notesWritten)
        m_session.saveProgress();
    if (!noteFailures.isEmpty())
        QMessageBox::warning(this, tr("Organise into Folders"),
                             tr("The notes couldn't be written into %Ln photo(s); they're organised anyway:\n\n%1",
                                nullptr, int(noteFailures.size()))
                                 .arg(noteFailures.mid(0, 10).join(QLatin1Char('\n'))));
    if (!ratingFailures.isEmpty())
        QMessageBox::warning(this, tr("Organise into Folders"),
                             tr("%Ln best shot(s) couldn't be rated, so the library won't know them "
                                "as best shots (star them there instead):\n\n%1",
                                nullptr, int(ratingFailures.size()))
                                 .arg(ratingFailures.mid(0, 10).join(QLatin1Char('\n'))));

    QList<organise::ShotMove> moves;
    int placeless = 0;   // renamed without a place: GPS, but it couldn't be found
    for (const organise::FolderMove &f : plan.folders) {
        for (int i : f.items) {
            const organise::Item &it = m_session.items().at(i);
            // Renaming only: into no folder, i.e. where it is.
            organise::ShotMove move{it.baseName, it.files, inPlace ? QString() : f.folderName, {}};
            if (sidecars.contains(i))
                move.files << sidecars.value(i);
            if (rename) {
                const QString place = shortPlace(m_model->places.value(placeKey(it)));
                if (it.hasGps() && m_model->unavailable.contains(placeKey(it)))
                    ++placeless;
                move.newBaseName = organise::OrganiseSession::renamedBase(f.folderName, place, it.taken);
                // Renaming where it is, under the name it has already: nothing to do.
                if (inPlace && move.newBaseName == it.baseName)
                    continue;
            }
            moves.append(move);
        }
    }
    // Rejects go to Rejects -- unless only renaming, when nothing moves.
    for (int i : inPlace ? QList<int>{} : plan.rejects) {
        const organise::Item &it = m_session.items().at(i);
        moves.append({it.baseName, it.files, QLatin1String(organise::OrganiseSession::kRejectsFolder)});
    }
    // Renamed where they are, they'd come back unnamed: their names, rejects
    // and the rest go with them to their new file names.
    QHash<QString, QString> renamedTo;
    const QString folder = m_session.folder();
    if (m_beforeFileChange)
        m_beforeFileChange();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const organise::OrganiseMover::Result result = organise::OrganiseMover::execute(folder, moves, &renamedTo);
    QApplication::restoreOverrideCursor();
    if (inPlace)
        m_session.carryProgressTo(renamedTo);
    if (!result.failures.isEmpty())
        QMessageBox::warning(this, tr("Organise into Folders"),
                             tr("%Ln photo(s) couldn't be moved and were left where they were:\n\n%1",
                                nullptr, int(result.failures.size()))
                                 .arg(result.failures.mid(0, 10).join(QLatin1Char('\n'))));
    emit statusMessage(
        (inPlace  ? tr("Renamed %Ln photo(s) where they are.", nullptr, result.moved)
         : rename ? tr("Organised and renamed %Ln photo(s).", nullptr, result.moved)
                : tr("Organised %Ln photo(s) into folders.", nullptr, result.moved))
            + (placeless > 0 ? QStringLiteral(" ")
                                   + tr("%Ln couldn't have their place found, so their names have "
                                        "just the date.", nullptr, placeless)
                             : QString()),
        10000);
    // Organised: it joins the library now (MainWindow catalogues it).
    QFile::remove(QDir(folder).filePath(QLatin1String(scan::FileScanner::kAwaitingOrganiseMarker)));
    emit organised(folder);
    openFolder(folder);
}

void OrganiseView::undoLast()
{
    const QString folder = m_session.folder();
    const organise::OrganiseMover::UndoPreview preview = organise::OrganiseMover::previewUndo(folder);
    if (folder.isEmpty() || preview.folders.isEmpty()) {
        QMessageBox::information(this, tr("Undo Organise"),
                                 tr("There's no Organise into Folders to undo in this folder."));
        return;
    }
    // Exactly what goes back: every folder of that organise.
    QString list = QStringLiteral("<ul>");
    for (const auto &f : preview.folders)
        list += QStringLiteral("<li><b>%1</b> — %2</li>")
                    .arg(f.name.isEmpty() || f.name == QLatin1String(".") ? tr("Renamed in this folder")
                                                                         : f.name.toHtmlEscaped(),
                         tr("%Ln photo(s)", nullptr, f.shots));
    list += QStringLiteral("</ul>");
    QString text = tr("<p>This undoes the whole <b>Organise into Folders</b> of %1 — every folder "
                      "it made, not just the last taxon named:</p>%2"
                      "<p>%Ln photo(s) go back into <i>%3</i> under their original file names, "
                      "keeping their names and rejects, and the folders are removed once empty.</p>",
                      nullptr, preview.shots)
                       .arg(QLocale().toString(preview.when, QLocale::LongFormat).toHtmlEscaped(), list,
                            QDir::toNativeSeparators(folder).toHtmlEscaped());
    if (preview.missing > 0)
        text += tr("<p><b>%Ln file(s)</b> have been moved or renamed since, and will be left where "
                   "they are.</p>",
                   nullptr, preview.missing);
    if (preview.earlier > 0)
        text += tr("<p>An earlier organise (%Ln in all) can be undone after this one.</p>", nullptr,
                   preview.earlier);
    QMessageBox box(QMessageBox::Question, tr("Undo Organise"), text, QMessageBox::NoButton, this);
    box.setTextFormat(Qt::RichText);
    QPushButton *go = box.addButton(tr("Put Them All Back"), QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() != go)
        return;
    if (m_beforeFileChange)
        m_beforeFileChange();
    const organise::OrganiseMover::Result result = organise::OrganiseMover::undo(folder);
    if (!result.failures.isEmpty())
        QMessageBox::warning(this, tr("Undo Organise"),
                             tr("%Ln file(s) couldn't be moved back and were left where they "
                                "are:\n\n%1",
                                nullptr, int(result.failures.size()))
                                 .arg(result.failures.mid(0, 10).join(QLatin1Char('\n'))));
    emit statusMessage(tr("Moved %Ln photo(s) back.", nullptr, result.moved), 8000);
    emit organised(folder);
    openFolder(folder);
}

} // namespace pl
