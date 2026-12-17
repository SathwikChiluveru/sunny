#pragma once
// Home-screen game list: folder nodes, filter bar, placeholder, context menus.
#include <QHash>
#include <QList>
#include <QString>
#include <QThreadPool>
#include <QTimer>
#include <QWidget>
#include <atomic>
#include <memory>

#include "ui/GameListWorker.h"

class QFileSystemWatcher;
class QLabel;
class QLineEdit;
class QModelIndex;
class QStackedWidget;
class QStandardItem;
class QStandardItemModel;
class QTreeView;

namespace Sunny {

class GameListFilterProxy;
class GameListPlaceholder;

class GameList : public QWidget {
    Q_OBJECT
public:
    enum Column {
        ColumnName = 0,
        ColumnGameCode,
        ColumnRegion,
        ColumnFileType,
        ColumnSize,
        ColumnPlayTime,
        ColumnCount
    };

    explicit GameList(QWidget* parent = nullptr);
    ~GameList() override;

    void populateAsync();          // rescan all dirs
    void addDirectoryDialog();     // pick a folder, save to Settings, rescan
    void setFilterVisible(bool visible);
    void focusFilter();
    bool isEmpty() const;          // true when no game directories are configured
    void saveInterfaceLayout();
    void loadInterfaceLayout();

signals:
    void gameChosen(const QString& path);
    void openSaveFolderRequested(const QString& path);
    void addDirectoryRequested();

protected:
    bool eventFilter(QObject* obj, QEvent* event) override;

private:
    void buildUi();
    void updateStack();
    void onEntriesReady(int generation, const QList<GameEntry>& entries);
    void onScanFinished(int generation, const ScanResult& result);
    void onDirectoryChanged(const QString& dir);
    void onActivated(const QModelIndex& proxyIndex);
    void onFilterTextChanged(const QString& text);
    void onExpandedChanged(const QModelIndex& proxyIndex, bool expanded);
    void showContextMenu(const QPoint& pos);
    void showHeaderContextMenu(const QPoint& pos);
    void updateResultCount();
    void requestAddDirectory();
    void focusTreeFromFilter();
    QStringList visibleGamePaths() const;

    void openSaveDataLocation(const QString& romPath);
    void openSaveStatesLocation(const QString& romPath);
    void deleteSaveData(const QString& romPath);
    void showProperties(const QString& romPath);

    QList<QStandardItem*> makeGameRow(const GameEntry& e) const;
    QList<QStandardItem*> makeDirRow(int index, const GameDir& dir) const;
    QList<QStandardItem*> makeAddDirRow() const;

    QStackedWidget* m_stack = nullptr;
    QWidget* m_listPage = nullptr;
    GameListPlaceholder* m_placeholder = nullptr;
    QTreeView* m_tree = nullptr;
    QStandardItemModel* m_model = nullptr;
    GameListFilterProxy* m_proxy = nullptr;

    QWidget* m_filterBar = nullptr;
    QLabel* m_filterLabel = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QLabel* m_filterResult = nullptr;

    QFileSystemWatcher* m_watcher = nullptr;
    QTimer m_rescanTimer;
    QHash<QString, QString> m_dirSignatures;

    QList<GameDir> m_dirs;
    QList<QStandardItem*> m_dirItems;          // column-0 item for each dir
    QHash<QString, GameEntry> m_entries;       // by path
    int m_totalGames = 0;

    QThreadPool m_pool;
    std::shared_ptr<GameInfoCache> m_cache;
    std::shared_ptr<std::atomic_bool> m_cancel;
    int m_generation = 0;
    bool m_autoResizeColumns = true;
};

} // namespace Sunny
