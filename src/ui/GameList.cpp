#include "ui/GameList.h"

#include <algorithm>
#include <functional>

#include <QAction>
#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QMetaMethod>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QProcess>
#include <QScreen>
#include <QSortFilterProxyModel>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include "app/Settings.h"
#include "core/RomLoader.h"
#include "core/SaveStates.h"

namespace Sunny {

namespace {

// Additive settings key (not in the shared contract): game-dir paths the user collapsed.
constexpr const char* kCollapsedDirsKey = "gamelist/collapsed";

constexpr int kIconSize = 32;

enum ItemType { TypeGame = 1, TypeDir = 2, TypeAddDir = 3 };

enum Role {
    TypeRole = Qt::UserRole + 1,
    PathRole,         // game: ROM path; dir: dir path
    DirIndexRole,     // dir: index into m_dirs
    SortRole,
    Line2Role,        // second line under the title in the Name column
    FilterTextRole,   // lower-cased searchable text
};

QString formatPlayTime(qint64 secs) {
    if (secs <= 0)
        return {};
    const qint64 h = secs / 3600;
    const qint64 m = (secs % 3600) / 60;
    return QStringLiteral("%1h %2m").arg(h).arg(m);
}

QString gameKeyFor(const QString& romPath, const QString& gameCode) {
    return gameCode.isEmpty() ? QFileInfo(romPath).completeBaseName() : gameCode;
}

void setRowRoles(const QList<QStandardItem*>& row, int type, const QString& path) {
    for (QStandardItem* it : row) {
        it->setData(type, TypeRole);
        it->setData(path, PathRole);
        it->setEditable(false);
    }
}

// Opens Explorer with the file selected, or the folder if the file doesn't exist.
void revealInExplorer(const QString& fileOrDir) {
    const QFileInfo fi(fileOrDir);
#ifdef Q_OS_WIN
    if (fi.exists() && fi.isFile()) {
        QProcess::startDetached(QStringLiteral("explorer.exe"),
                                {QStringLiteral("/select,"), QDir::toNativeSeparators(fi.absoluteFilePath())});
        return;
    }
#endif
    const QString dir = fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
    QDir().mkpath(dir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void execMenu(QMenu& menu, const QPoint& globalPos) {
    if (QScreen* screen = QGuiApplication::screenAt(globalPos))
        menu.setScreen(screen);
    menu.exec(globalPos);
}

} // namespace

// ---------------------------------------------------------------------------
// Filter proxy: recursive, word-order-insensitive; folder order is fixed.

class GameListFilterProxy : public QSortFilterProxyModel {
public:
    explicit GameListFilterProxy(QObject* parent) : QSortFilterProxyModel(parent) {
        setRecursiveFilteringEnabled(true);
        setDynamicSortFilter(true);
        setSortRole(SortRole);
        setSortCaseSensitivity(Qt::CaseInsensitive);
    }

    void setFilterWords(const QString& text) {
        const QStringList words = text.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (words == m_words)
            return;
        m_words = words;
        invalidateFilter();
    }

    bool hasFilter() const { return !m_words.isEmpty(); }

    bool matchesSource(const QModelIndex& src) const {
        if (m_words.isEmpty())
            return true;
        const QString hay = src.data(FilterTextRole).toString();
        for (const QString& w : m_words)
            if (!hay.contains(w))
                return false;
        return true;
    }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override {
        const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
        const int type = idx.data(TypeRole).toInt();
        if (m_words.isEmpty())
            return true;
        if (type == TypeGame)
            return matchesSource(idx);
        return false;  // folders appear via recursive filtering when a child matches
    }

    bool lessThan(const QModelIndex& l, const QModelIndex& r) const override {
        const int lt = l.data(TypeRole).toInt();
        const int rt = r.data(TypeRole).toInt();
        if (lt != TypeGame || rt != TypeGame) {
            // Keep folders (and the "add" row) in configured order regardless of direction.
            const bool asc = sortOrder() == Qt::AscendingOrder;
            return asc ? l.row() < r.row() : l.row() > r.row();
        }
        const QVariant lv = l.data(SortRole);
        const QVariant rv = r.data(SortRole);
        if (lv.typeId() == QMetaType::LongLong || lv.typeId() == QMetaType::Int)
            return lv.toLongLong() < rv.toLongLong();
        const int c = QString::compare(lv.toString(), rv.toString(), Qt::CaseInsensitive);
        if (c != 0)
            return c < 0;
        // Tie-break by title so equal codes/regions stay readable.
        return QString::compare(l.siblingAtColumn(0).data(SortRole).toString(),
                                r.siblingAtColumn(0).data(SortRole).toString(),
                                Qt::CaseInsensitive) < 0;
    }

private:
    QStringList m_words;
};

// ---------------------------------------------------------------------------
// Name column: 32px icon + title, smaller second line underneath.

class GameNameDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override {
        if (index.data(TypeRole).toInt() != TypeGame) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        const QString title = opt.text;
        const QString line2 = index.data(Line2Role).toString();
        const QPixmap pm = index.data(Qt::DecorationRole).value<QPixmap>();

        opt.text.clear();
        opt.icon = QIcon();
        opt.features.setFlag(QStyleOptionViewItem::HasDecoration, false);
        const QWidget* w = opt.widget;
        QStyle* style = w ? w->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, w);

        painter->save();
        const QRect r = opt.rect.adjusted(4, 0, -4, 0);
        const QRect iconRect(r.left(), r.top() + (r.height() - kIconSize) / 2, kIconSize, kIconSize);
        if (!pm.isNull())
            painter->drawPixmap(iconRect, pm);  // no smoothing: keep pixel art crisp

        const bool selected = opt.state & QStyle::State_Selected;
        const QPalette::ColorGroup cg = (opt.state & QStyle::State_Enabled)
                                            ? ((opt.state & QStyle::State_Active) ? QPalette::Normal
                                                                                   : QPalette::Inactive)
                                            : QPalette::Disabled;
        QColor fg = opt.palette.color(cg, selected ? QPalette::HighlightedText : QPalette::Text);
        QColor fg2 = fg;
        fg2.setAlphaF(selected ? 0.85f : 0.65f);

        const QFont f1 = opt.font;
        QFont f2 = opt.font;
        f2.setPointSizeF(f1.pointSizeF() > 0 ? f1.pointSizeF() * 0.85 : 8.0);
        const QFontMetrics fm1(f1), fm2(f2);

        const int textLeft = iconRect.right() + 8;
        const int textWidth = qMax(0, r.right() - textLeft);
        const int totalH = fm1.height() + (line2.isEmpty() ? 0 : fm2.height());
        int y = r.top() + (r.height() - totalH) / 2;

        painter->setFont(f1);
        painter->setPen(fg);
        painter->drawText(QRect(textLeft, y, textWidth, fm1.height()), Qt::AlignLeft | Qt::AlignVCenter,
                          fm1.elidedText(title, Qt::ElideRight, textWidth));
        y += fm1.height();
        if (!line2.isEmpty()) {
            painter->setFont(f2);
            painter->setPen(fg2);
            painter->drawText(QRect(textLeft, y, textWidth, fm2.height()),
                              Qt::AlignLeft | Qt::AlignVCenter,
                              fm2.elidedText(line2, Qt::ElideRight, textWidth));
        }
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        if (index.data(TypeRole).toInt() != TypeGame)
            return QStyledItemDelegate::sizeHint(option, index);
        QFont f2 = option.font;
        f2.setPointSizeF(option.font.pointSizeF() > 0 ? option.font.pointSizeF() * 0.85 : 8.0);
        const QFontMetrics fm1(option.font), fm2(f2);
        const QString title = index.data(Qt::DisplayRole).toString();
        const QString line2 = index.data(Line2Role).toString();
        const int w = 4 + kIconSize + 8 +
                      qMax(fm1.horizontalAdvance(title), fm2.horizontalAdvance(line2)) + 8;
        const int h = qMax(kIconSize + 8, fm1.height() + fm2.height() + 8);
        return {w, h};
    }
};

// ---------------------------------------------------------------------------
// Placeholder shown when no folders are configured.

class GameListPlaceholder : public QWidget {
public:
    explicit GameListPlaceholder(std::function<void()> onDoubleClick, QWidget* parent = nullptr)
        : QWidget(parent), m_onDoubleClick(std::move(onDoubleClick)) {
        auto* layout = new QVBoxLayout(this);
        layout->setAlignment(Qt::AlignCenter);

        auto* image = new QLabel(this);
        image->setPixmap(QIcon(QStringLiteral(":/icons/plus.svg")).pixmap(200, 200));
        image->setAlignment(Qt::AlignHCenter);

        auto* text = new QLabel(tr("Double-click to add a new folder to the game list"), this);
        QFont font = text->font();
        font.setPointSize(20);
        text->setFont(font);
        text->setAlignment(Qt::AlignHCenter);
        text->setWordWrap(true);

        layout->addWidget(image);
        layout->addWidget(text);
    }

protected:
    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && m_onDoubleClick)
            m_onDoubleClick();
    }

private:
    std::function<void()> m_onDoubleClick;
};

// ---------------------------------------------------------------------------
// GameList

GameList::GameList(QWidget* parent)
    : QWidget(parent),
      m_cache(std::make_shared<GameInfoCache>()),
      m_cancel(std::make_shared<std::atomic_bool>(false)) {
    m_pool.setMaxThreadCount(1);

    m_rescanTimer.setSingleShot(true);
    m_rescanTimer.setInterval(750);
    connect(&m_rescanTimer, &QTimer::timeout, this, &GameList::populateAsync);

    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, &GameList::onDirectoryChanged);

    buildUi();
    loadInterfaceLayout();
    setFilterVisible(Settings::get().value(QString::fromLatin1(Keys::ShowFilterBar), true).toBool());

    m_dirs = loadGameDirs();
    updateStack();

    // Populate once if the owner hasn't asked for it by the time the event loop runs.
    QTimer::singleShot(0, this, [this] {
        if (m_generation == 0)
            populateAsync();
    });
}

GameList::~GameList() {
    m_cancel->store(true);
    m_pool.waitForDone();
}

void GameList::buildUi() {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    m_stack = new QStackedWidget(this);
    outer->addWidget(m_stack);

    // --- list page
    m_listPage = new QWidget(m_stack);
    auto* listLayout = new QVBoxLayout(m_listPage);
    listLayout->setContentsMargins(0, 0, 0, 0);
    listLayout->setSpacing(0);

    m_model = new QStandardItemModel(0, ColumnCount, this);
    m_model->setHeaderData(ColumnName, Qt::Horizontal, tr("Name"));
    m_model->setHeaderData(ColumnGameCode, Qt::Horizontal, tr("Game Code"));
    m_model->setHeaderData(ColumnRegion, Qt::Horizontal, tr("Region"));
    m_model->setHeaderData(ColumnFileType, Qt::Horizontal, tr("File type"));
    m_model->setHeaderData(ColumnSize, Qt::Horizontal, tr("Size"));
    m_model->setHeaderData(ColumnPlayTime, Qt::Horizontal, tr("Play time"));

    m_proxy = new GameListFilterProxy(this);
    m_proxy->setSourceModel(m_model);

    m_tree = new QTreeView(m_listPage);
    m_tree->setModel(m_proxy);
    m_tree->setAlternatingRowColors(true);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tree->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_tree->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tree->setSortingEnabled(true);
    m_tree->setUniformRowHeights(false);
    m_tree->setIconSize(QSize(kIconSize, kIconSize));
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setStyleSheet(QStringLiteral("QTreeView{ border: none; }"));
    m_tree->setItemDelegateForColumn(ColumnName, new GameNameDelegate(m_tree));
    m_tree->header()->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->header()->setStretchLastSection(true);
    m_tree->header()->setSectionsMovable(true);

    connect(m_tree, &QTreeView::activated, this, &GameList::onActivated);
    connect(m_tree, &QTreeView::customContextMenuRequested, this, &GameList::showContextMenu);
    connect(m_tree->header(), &QHeaderView::customContextMenuRequested, this,
            &GameList::showHeaderContextMenu);
    connect(m_tree, &QTreeView::expanded, this,
            [this](const QModelIndex& i) { onExpandedChanged(i, true); });
    connect(m_tree, &QTreeView::collapsed, this,
            [this](const QModelIndex& i) { onExpandedChanged(i, false); });
    // Re-expand folders that reappear after the filter hid them.
    connect(m_proxy, &QAbstractItemModel::rowsInserted, this,
            [this](const QModelIndex& parent, int first, int last) {
                if (parent.isValid())
                    return;
                const QStringList collapsed =
                    Settings::get().value(QString::fromLatin1(kCollapsedDirsKey)).toStringList();
                const bool filtering = m_proxy->hasFilter();
                for (int r = first; r <= last; ++r) {
                    const QModelIndex idx = m_proxy->index(r, 0);
                    if (idx.data(TypeRole).toInt() == TypeDir)
                        m_tree->setExpanded(idx, filtering ||
                                                     !collapsed.contains(idx.data(PathRole).toString()));
                }
            });

    // --- filter bar
    m_filterBar = new QWidget(m_listPage);
    auto* fl = new QHBoxLayout(m_filterBar);
    fl->setContentsMargins(8, 8, 8, 8);
    fl->setSpacing(10);
    m_filterLabel = new QLabel(tr("Filter:"), m_filterBar);
    m_filterEdit = new QLineEdit(m_filterBar);
    m_filterEdit->setPlaceholderText(tr("Enter pattern to filter"));
    m_filterEdit->setClearButtonEnabled(true);
    m_filterEdit->installEventFilter(this);
    m_filterResult = new QLabel(m_filterBar);
    fl->addWidget(m_filterLabel);
    fl->addWidget(m_filterEdit, 1);
    fl->addWidget(m_filterResult);
    connect(m_filterEdit, &QLineEdit::textChanged, this, &GameList::onFilterTextChanged);

    listLayout->addWidget(m_tree, 1);
    listLayout->addWidget(m_filterBar);

    // --- placeholder
    m_placeholder = new GameListPlaceholder([this] { requestAddDirectory(); }, m_stack);

    m_stack->addWidget(m_listPage);
    m_stack->addWidget(m_placeholder);

    updateResultCount();
}

void GameList::updateStack() {
    m_stack->setCurrentWidget(m_dirs.isEmpty() ? static_cast<QWidget*>(m_placeholder) : m_listPage);
}

bool GameList::isEmpty() const {
    return m_dirs.isEmpty();
}

void GameList::setFilterVisible(bool visible) {
    m_filterBar->setVisible(visible);
    if (!visible)
        m_filterEdit->clear();
}

void GameList::focusFilter() {
    if (!m_filterBar->isVisible() || m_stack->currentWidget() != m_listPage)
        return;
    m_filterEdit->setFocus(Qt::ShortcutFocusReason);
    m_filterEdit->selectAll();
}

void GameList::saveInterfaceLayout() {
    Settings::get().setValue(QString::fromLatin1(Keys::GameListHeader), m_tree->header()->saveState());
}

void GameList::loadInterfaceLayout() {
    QHeaderView* header = m_tree->header();
    const QByteArray state = Settings::get().value(QString::fromLatin1(Keys::GameListHeader)).toByteArray();
    if (!state.isEmpty() && header->restoreState(state)) {
        m_autoResizeColumns = false;
    } else {
        m_autoResizeColumns = true;
        header->resizeSection(ColumnName, 400);
        m_tree->sortByColumn(ColumnName, Qt::AscendingOrder);
    }
    // Sorting is driven by the header indicator; make sure the proxy follows it.
    m_proxy->sort(header->sortIndicatorSection(), header->sortIndicatorOrder());
}

// ---------------------------------------------------------------------------
// Population

QList<QStandardItem*> GameList::makeDirRow(int index, const GameDir& dir) const {
    QList<QStandardItem*> row;
    auto* name = new QStandardItem;
    const bool exists = QFileInfo(dir.path).isDir();
    name->setData(QDir::toNativeSeparators(dir.path), Qt::DisplayRole);
    name->setData(QIcon(QStringLiteral(":/icons/folder.svg")), Qt::DecorationRole);
    name->setData(index, DirIndexRole);
    name->setToolTip(exists ? QDir::toNativeSeparators(dir.path)
                            : tr("%1 (folder not found)").arg(QDir::toNativeSeparators(dir.path)));
    if (!exists)
        name->setForeground(QApplication::palette().brush(QPalette::Disabled, QPalette::Text));
    row << name;
    for (int c = 1; c < ColumnCount; ++c)
        row << new QStandardItem;
    setRowRoles(row, TypeDir, dir.path);
    for (QStandardItem* it : row)
        it->setData(index, DirIndexRole);
    return row;
}

QList<QStandardItem*> GameList::makeAddDirRow() const {
    QList<QStandardItem*> row;
    auto* name = new QStandardItem;
    name->setData(tr("Add New Game Directory"), Qt::DisplayRole);
    name->setData(QIcon(QStringLiteral(":/icons/plus.svg")), Qt::DecorationRole);
    row << name;
    for (int c = 1; c < ColumnCount; ++c)
        row << new QStandardItem;
    setRowRoles(row, TypeAddDir, QString());
    return row;
}

QList<QStandardItem*> GameList::makeGameRow(const GameEntry& e) const {
    const QString title = (e.hasInfo && !e.info.title.isEmpty()) ? e.info.title
                                                                  : QFileInfo(e.fileName).completeBaseName();
    QString line2 = e.hasInfo ? e.info.subtitle : QString();
    if (line2.isEmpty())
        line2 = e.fileName;

    QPixmap pm;
    if (e.hasInfo && !e.info.icon.isNull()) {
        pm = QPixmap::fromImage(e.info.icon);
    } else {
        pm = QPixmap(kIconSize, kIconSize);
        pm.fill(Qt::transparent);
    }

    const QString code = e.hasInfo ? e.info.gameCode : QString();
    const QString region = e.hasInfo ? e.info.region : QString();
    qint64 playSecs = 0;
    if (!code.isEmpty())
        playSecs = Settings::get().value(QString::fromLatin1(Keys::PlayTimePrefix) + code, 0).toLongLong();

    auto* name = new QStandardItem;
    name->setData(title, Qt::DisplayRole);
    name->setData(line2, Line2Role);
    name->setData(pm, Qt::DecorationRole);
    name->setData(title.toLower(), SortRole);
    name->setToolTip(QDir::toNativeSeparators(e.path));
    name->setData(QStringList{title, e.info.subtitle, code, e.fileName, e.info.internalTitle}
                      .join(QLatin1Char(' '))
                      .toLower(),
                  FilterTextRole);

    auto* codeItem = new QStandardItem(code);
    codeItem->setData(code, SortRole);
    auto* regionItem = new QStandardItem(region);
    regionItem->setData(region, SortRole);
    auto* typeItem = new QStandardItem(e.fileType);
    typeItem->setData(e.fileType, SortRole);
    auto* sizeItem = new QStandardItem(QLocale().formattedDataSize(e.size, 1, QLocale::DataSizeTraditionalFormat));
    sizeItem->setData(qlonglong(e.size), SortRole);
    sizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto* playItem = new QStandardItem(formatPlayTime(playSecs));
    playItem->setData(qlonglong(playSecs), SortRole);

    QList<QStandardItem*> row{name, codeItem, regionItem, typeItem, sizeItem, playItem};
    setRowRoles(row, TypeGame, e.path);
    return row;
}

void GameList::populateAsync() {
    m_rescanTimer.stop();
    m_dirs = loadGameDirs();
    updateStack();

    // Cancel any scan in flight; its results are dropped via the generation check.
    m_cancel->store(true);
    m_cancel = std::make_shared<std::atomic_bool>(false);
    const int gen = ++m_generation;

    m_model->removeRows(0, m_model->rowCount());
    m_entries.clear();
    m_dirItems.clear();
    m_totalGames = 0;

    for (int i = 0; i < m_dirs.size(); ++i) {
        const QList<QStandardItem*> row = makeDirRow(i, m_dirs.at(i));
        m_model->appendRow(row);
        m_dirItems << row.first();
    }
    if (!m_dirs.isEmpty())
        m_model->appendRow(makeAddDirRow());

    const QStringList collapsed =
        Settings::get().value(QString::fromLatin1(kCollapsedDirsKey)).toStringList();
    for (QStandardItem* it : std::as_const(m_dirItems)) {
        const QModelIndex pi = m_proxy->mapFromSource(it->index());
        if (pi.isValid())
            m_tree->setExpanded(pi, !collapsed.contains(it->data(PathRole).toString()));
    }
    updateResultCount();

    if (m_dirs.isEmpty())
        return;

    const QList<GameDir> dirs = m_dirs;
    const std::shared_ptr<GameInfoCache> cache = m_cache;
    const std::shared_ptr<std::atomic_bool> cancel = m_cancel;

    (void)QtConcurrent::run(&m_pool, [this, dirs, cache, cancel, gen] {
        const ScanResult result =
            scanGameDirs(dirs, *cache, *cancel, [this, gen](const QList<GameEntry>& batch) {
                QMetaObject::invokeMethod(
                    this, [this, gen, batch] { onEntriesReady(gen, batch); }, Qt::QueuedConnection);
            });
        if (!cancel->load()) {
            QMetaObject::invokeMethod(
                this, [this, gen, result] { onScanFinished(gen, result); }, Qt::QueuedConnection);
        }
    });
}

void GameList::onEntriesReady(int generation, const QList<GameEntry>& entries) {
    if (generation != m_generation)
        return;
    for (const GameEntry& e : entries) {
        if (e.dirIndex < 0 || e.dirIndex >= m_dirItems.size())
            continue;
        m_dirItems.at(e.dirIndex)->appendRow(makeGameRow(e));
        m_entries.insert(e.path, e);
        ++m_totalGames;
    }
    updateResultCount();
}

void GameList::onScanFinished(int generation, const ScanResult& result) {
    if (generation != m_generation)
        return;

    const QStringList old = m_watcher->directories();
    if (!old.isEmpty())
        m_watcher->removePaths(old);
    constexpr qsizetype kMaxWatched = 5000;
    const QStringList watch = result.watchDirs.mid(0, kMaxWatched);
    if (!watch.isEmpty())
        m_watcher->addPaths(watch);
    m_dirSignatures = result.signatures;

    if (m_autoResizeColumns) {
        for (int c = 1; c < ColumnCount; ++c)
            m_tree->resizeColumnToContents(c);
        m_autoResizeColumns = false;
    }
    updateResultCount();
}

void GameList::onDirectoryChanged(const QString& dir) {
    // Ignore changes that don't touch ROMs or subfolders (e.g. .sav writes).
    const auto it = m_dirSignatures.constFind(dir);
    if (it != m_dirSignatures.constEnd() && directorySignature(dir) == it.value())
        return;
    m_rescanTimer.start();
}

// ---------------------------------------------------------------------------
// Directories

void GameList::requestAddDirectory() {
    if (isSignalConnected(QMetaMethod::fromSignal(&GameList::addDirectoryRequested)))
        emit addDirectoryRequested();
    else
        addDirectoryDialog();
}

void GameList::addDirectoryDialog() {
    const QString picked = QFileDialog::getExistingDirectory(this, tr("Select Directory"));
    if (picked.isEmpty())
        return;
    const QString path = QDir::cleanPath(QFileInfo(picked).absoluteFilePath());

    QList<GameDir> dirs = loadGameDirs();
    for (const GameDir& d : std::as_const(dirs)) {
        if (QDir::cleanPath(d.path).compare(path, Qt::CaseInsensitive) == 0) {
            QMessageBox::information(this, tr("Add Game Directory"),
                                     tr("The selected directory is already in the game list."));
            return;
        }
    }

    dirs << GameDir{path, true};  // subfolders are scanned by default; toggle via right-click
    saveGameDirs(dirs);
    populateAsync();
}

void GameList::onExpandedChanged(const QModelIndex& proxyIndex, bool expanded) {
    if (proxyIndex.data(TypeRole).toInt() != TypeDir || m_proxy->hasFilter())
        return;  // don't record the auto-expansion that filtering causes
    const QString path = proxyIndex.data(PathRole).toString();
    QStringList collapsed = Settings::get().value(QString::fromLatin1(kCollapsedDirsKey)).toStringList();
    const bool had = collapsed.contains(path);
    if (expanded && had)
        collapsed.removeAll(path);
    else if (!expanded && !had)
        collapsed << path;
    else
        return;
    Settings::get().setValue(QString::fromLatin1(kCollapsedDirsKey), collapsed);
}

// ---------------------------------------------------------------------------
// Activation / filter

void GameList::onActivated(const QModelIndex& proxyIndex) {
    const QModelIndex idx = proxyIndex.siblingAtColumn(0);
    switch (idx.data(TypeRole).toInt()) {
    case TypeGame: {
        const QString path = idx.data(PathRole).toString();
        const QFileInfo fi(path);
        if (path.isEmpty() || !fi.exists() || fi.isDir())
            return;
        emit gameChosen(path);
        break;
    }
    case TypeAddDir:
        requestAddDirectory();
        break;
    default:
        break;
    }
}

void GameList::onFilterTextChanged(const QString& text) {
    m_proxy->setFilterWords(text);
    if (m_proxy->hasFilter())
        m_tree->expandAll();
    else {
        const QStringList collapsed =
            Settings::get().value(QString::fromLatin1(kCollapsedDirsKey)).toStringList();
        for (int r = 0; r < m_proxy->rowCount(); ++r) {
            const QModelIndex idx = m_proxy->index(r, 0);
            if (idx.data(TypeRole).toInt() == TypeDir)
                m_tree->setExpanded(idx, !collapsed.contains(idx.data(PathRole).toString()));
        }
    }
    updateResultCount();
}

QStringList GameList::visibleGamePaths() const {
    QStringList out;
    for (QStandardItem* dir : m_dirItems) {
        for (int r = 0; r < dir->rowCount(); ++r) {
            const QModelIndex src = dir->child(r, 0)->index();
            if (m_proxy->matchesSource(src))
                out << src.data(PathRole).toString();
        }
    }
    return out;
}

void GameList::updateResultCount() {
    const int visible = m_proxy->hasFilter() ? int(visibleGamePaths().size()) : m_totalGames;
    m_filterResult->setText(tr("%1 of %2 result(s)").arg(visible).arg(m_totalGames));
}

void GameList::focusTreeFromFilter() {
    m_tree->setFocus(Qt::TabFocusReason);
    if (m_tree->currentIndex().isValid())
        return;
    // Select the first visible game.
    for (int r = 0; r < m_proxy->rowCount(); ++r) {
        const QModelIndex dir = m_proxy->index(r, 0);
        if (m_proxy->rowCount(dir) > 0) {
            m_tree->expand(dir);
            m_tree->setCurrentIndex(m_proxy->index(0, 0, dir));
            return;
        }
    }
}

bool GameList::eventFilter(QObject* obj, QEvent* event) {
    if (obj == m_filterEdit && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        switch (ke->key()) {
        case Qt::Key_Escape:
            if (!m_filterEdit->text().isEmpty()) {
                m_filterEdit->clear();
                return true;
            }
            break;
        case Qt::Key_Return:
        case Qt::Key_Enter: {
            const QStringList visible = visibleGamePaths();
            if (m_proxy->hasFilter() && visible.size() == 1) {
                const QString path = visible.first();
                m_filterEdit->clear();  // users usually pick a different game next time
                emit gameChosen(path);
                return true;
            }
            break;
        }
        case Qt::Key_Up:
        case Qt::Key_Down:
        case Qt::Key_Tab:
            focusTreeFromFilter();
            return true;
        default:
            break;
        }
    }
    return QWidget::eventFilter(obj, event);
}

// ---------------------------------------------------------------------------
// Context menus

void GameList::showHeaderContextMenu(const QPoint& pos) {
    QHeaderView* header = m_tree->header();
    QMenu menu(this);
    for (int c = 1; c < ColumnCount; ++c) {
        QAction* a = menu.addAction(m_model->headerData(c, Qt::Horizontal).toString());
        a->setCheckable(true);
        a->setChecked(!header->isSectionHidden(c));
        connect(a, &QAction::toggled, this, [header, c](bool on) { header->setSectionHidden(c, !on); });
    }
    execMenu(menu, header->viewport()->mapToGlobal(pos));
}

void GameList::showContextMenu(const QPoint& pos) {
    const QModelIndex idx = m_tree->indexAt(pos).siblingAtColumn(0);
    if (!idx.isValid())
        return;
    const QPoint global = m_tree->viewport()->mapToGlobal(pos);
    const QString path = idx.data(PathRole).toString();
    QMenu menu(this);

    switch (idx.data(TypeRole).toInt()) {
    case TypeGame: {
        QAction* openSave = menu.addAction(tr("Open Save Data Location"));
        QAction* openStates = menu.addAction(tr("Open Save States Location"));
        menu.addSeparator();
        QAction* del = menu.addAction(tr("Delete Save Data"));
        del->setEnabled(QFileInfo::exists(batterySavePath(path)));
        menu.addSeparator();
        QAction* props = menu.addAction(tr("Properties"));

        connect(openSave, &QAction::triggered, this, [this, path] {
            if (isSignalConnected(QMetaMethod::fromSignal(&GameList::openSaveFolderRequested)))
                emit openSaveFolderRequested(path);
            else
                openSaveDataLocation(path);
        });
        connect(openStates, &QAction::triggered, this, [this, path] { openSaveStatesLocation(path); });
        connect(del, &QAction::triggered, this, [this, path] { deleteSaveData(path); });
        connect(props, &QAction::triggered, this, [this, path] { showProperties(path); });
        break;
    }
    case TypeDir: {
        const int dirIndex = idx.data(DirIndexRole).toInt();
        if (dirIndex < 0 || dirIndex >= m_dirs.size())
            return;
        const GameDir dir = m_dirs.at(dirIndex);

        QAction* open = menu.addAction(tr("Open Directory Location"));
        QAction* rescan = menu.addAction(tr("Rescan"));
        menu.addSeparator();
        QAction* deep = menu.addAction(tr("Scan Subfolders"));
        deep->setCheckable(true);
        deep->setChecked(dir.recursive);
        menu.addSeparator();
        QAction* remove = menu.addAction(tr("Remove Game Directory"));

        open->setEnabled(QFileInfo(dir.path).isDir());
        connect(open, &QAction::triggered, this, [dir] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(dir.path));
        });
        connect(rescan, &QAction::triggered, this, &GameList::populateAsync);
        connect(deep, &QAction::toggled, this, [this, dir](bool on) {
            QList<GameDir> dirs = loadGameDirs();
            for (GameDir& d : dirs)
                if (d.path == dir.path)
                    d.recursive = on;
            saveGameDirs(dirs);
            populateAsync();
        });
        connect(remove, &QAction::triggered, this, [this, dir] {
            QList<GameDir> dirs = loadGameDirs();
            dirs.erase(std::remove_if(dirs.begin(), dirs.end(),
                                      [&](const GameDir& d) { return d.path == dir.path; }),
                       dirs.end());
            saveGameDirs(dirs);
            QStringList collapsed =
                Settings::get().value(QString::fromLatin1(kCollapsedDirsKey)).toStringList();
            if (collapsed.removeAll(dir.path) > 0)
                Settings::get().setValue(QString::fromLatin1(kCollapsedDirsKey), collapsed);
            populateAsync();
        });
        break;
    }
    case TypeAddDir: {
        QAction* add = menu.addAction(tr("Add New Game Directory"));
        connect(add, &QAction::triggered, this, &GameList::requestAddDirectory);
        break;
    }
    default:
        return;
    }
    execMenu(menu, global);
}

// ---------------------------------------------------------------------------
// Game actions

void GameList::openSaveDataLocation(const QString& romPath) {
    revealInExplorer(batterySavePath(romPath));
}

void GameList::openSaveStatesLocation(const QString& romPath) {
    const auto it = m_entries.constFind(romPath);
    const QString code = (it != m_entries.constEnd() && it->hasInfo) ? it->info.gameCode : QString();
    const QString dir = QFileInfo(stateFilePath(gameKeyFor(romPath, code), 1)).absolutePath();
    QDir().mkpath(dir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void GameList::deleteSaveData(const QString& romPath) {
    const QString save = batterySavePath(romPath);
    if (!QFileInfo::exists(save)) {
        QMessageBox::information(this, tr("Delete Save Data"), tr("This game has no save data."));
        return;
    }
    const auto it = m_entries.constFind(romPath);
    const QString title = (it != m_entries.constEnd() && it->hasInfo && !it->info.title.isEmpty())
                              ? it->info.title
                              : QFileInfo(romPath).completeBaseName();
    const auto answer = QMessageBox::warning(
        this, tr("Delete Save Data"),
        tr("Delete the save data for \"%1\"?\n\n%2\n\nThis cannot be undone.")
            .arg(title, QDir::toNativeSeparators(save)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    if (!QFile::remove(save)) {
        QMessageBox::critical(this, tr("Delete Save Data"),
                              tr("Could not delete %1.").arg(QDir::toNativeSeparators(save)));
    }
}

void GameList::showProperties(const QString& romPath) {
    const auto it = m_entries.constFind(romPath);
    if (it == m_entries.constEnd())
        return;
    const GameEntry& e = it.value();
    const QString save = batterySavePath(romPath);
    const qint64 secs = e.hasInfo && !e.info.gameCode.isEmpty()
                            ? Settings::get()
                                  .value(QString::fromLatin1(Keys::PlayTimePrefix) + e.info.gameCode, 0)
                                  .toLongLong()
                            : 0;

    auto row = [](const QString& k, const QString& v) {
        return QStringLiteral("<tr><td><b>%1</b>&nbsp;&nbsp;</td><td>%2</td></tr>")
            .arg(k.toHtmlEscaped(), v.isEmpty() ? QStringLiteral("-") : v.toHtmlEscaped());
    };
    QString html = QStringLiteral("<table>");
    html += row(tr("Title"), e.hasInfo ? e.info.title : QFileInfo(e.fileName).completeBaseName());
    if (e.hasInfo && !e.info.subtitle.isEmpty())
        html += row(tr("Subtitle"), e.info.subtitle);
    html += row(tr("Internal name"), e.hasInfo ? e.info.internalTitle : QString());
    html += row(tr("Game code"), e.hasInfo ? e.info.gameCode : QString());
    html += row(tr("Maker code"), e.hasInfo ? e.info.makerCode : QString());
    html += row(tr("Region"), e.hasInfo ? e.info.region : QString());
    html += row(tr("File type"), e.fileType);
    html += row(tr("Size"), QStringLiteral("%1 (%2 bytes)")
                                .arg(QLocale().formattedDataSize(e.size, 1, QLocale::DataSizeTraditionalFormat))
                                .arg(QLocale().toString(e.size)));
    html += row(tr("Play time"), formatPlayTime(secs));
    html += row(tr("Path"), QDir::toNativeSeparators(e.path));
    html += row(tr("Save file"), QDir::toNativeSeparators(save) +
                                     (QFileInfo::exists(save) ? QString() : tr(" (none yet)")));
    html += QStringLiteral("</table>");

    QMessageBox box(this);
    box.setWindowTitle(tr("Properties"));
    box.setTextFormat(Qt::RichText);
    box.setText(html);
    if (e.hasInfo && !e.info.icon.isNull())
        box.setIconPixmap(QPixmap::fromImage(e.info.icon.scaled(64, 64, Qt::KeepAspectRatio,
                                                                 Qt::FastTransformation)));
    box.setStandardButtons(QMessageBox::Ok);
    box.exec();
}

} // namespace Sunny
