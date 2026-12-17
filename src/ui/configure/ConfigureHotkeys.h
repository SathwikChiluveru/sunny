#pragma once
// Configure > Hotkeys tab: Action | Hotkey tree, double-click to capture.
#include "input/Hotkeys.h"

#include <QKeySequence>
#include <QWidget>
#include <array>

class QModelIndex;
class QStandardItem;
class QStandardItemModel;
class QTreeView;

namespace Sunny {

class ConfigureHotkeys : public QWidget {
    Q_OBJECT
public:
    explicit ConfigureHotkeys(QWidget* parent = nullptr);
    ~ConfigureHotkeys() override;

    void applyConfiguration();

private:
    void populate();
    void refreshRow(int hotkey);
    void configure(const QModelIndex& index);
    void showContextMenu(const QPoint& pos);
    // Returns the hotkey (index) already using seq, or -1.
    int findConflict(const QKeySequence& seq, int except) const;
    // Asks about conflicts; returns false if the user cancelled.
    bool resolveConflicts(int hotkey, const QKeySequence& seq);
    void restoreDefaults();
    void clearAll();
    int hotkeyFromIndex(const QModelIndex& index) const;

    QTreeView* m_view = nullptr;
    QStandardItemModel* m_model = nullptr;
    QStandardItem* m_group = nullptr;
    std::array<QKeySequence, kHotkeyCount> m_seqs{};
};

} // namespace Sunny
