#include "ui/configure/ConfigureHotkeys.h"

#include "input/Bindings.h"

#include <QAbstractButton>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QShowEvent>
#include <QStandardItemModel>
#include <QTreeView>
#include <QVBoxLayout>

namespace Sunny {

namespace {

constexpr int kActionColumn = 0;
constexpr int kHotkeyColumn = 1;
constexpr int kHotkeyRole = Qt::UserRole + 1;

// Modal dialog that records a single key combination (modifiers + key).
// Every key, including Tab and Esc, is recordable; OK/Cancel are mouse-only.
class HotkeyCaptureDialog : public QDialog {
public:
    explicit HotkeyCaptureDialog(QWidget* parent)
        : QDialog(parent)
    {
        setWindowTitle(tr("Enter a Hotkey"));
        auto* layout = new QVBoxLayout(this);
        auto* hint = new QLabel(tr("Press a key combination."), this);
        m_display = new QLabel(this);
        m_display->setAlignment(Qt::AlignCenter);
        m_display->setFrameShape(QFrame::StyledPanel);
        m_display->setMinimumWidth(240);
        m_display->setMinimumHeight(32);
        QFont f = m_display->font();
        f.setPointSizeF(f.pointSizeF() * 1.3);
        m_display->setFont(f);

        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        for (QAbstractButton* b : buttons->buttons())
            b->setFocusPolicy(Qt::NoFocus);
        m_ok = buttons->button(QDialogButtonBox::Ok);
        m_ok->setEnabled(false);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

        layout->addWidget(hint);
        layout->addWidget(m_display);
        layout->addWidget(buttons);
        setFocusPolicy(Qt::StrongFocus);
    }

    QKeySequence sequence() const { return m_seq; }

protected:
    bool event(QEvent* e) override
    {
        if (e->type() == QEvent::ShortcutOverride) {
            e->accept();
            return true;
        }
        if (e->type() == QEvent::KeyPress) {
            handleKey(static_cast<QKeyEvent*>(e));
            return true;
        }
        if (e->type() == QEvent::KeyRelease)
            return true;
        return QDialog::event(e);
    }

    void showEvent(QShowEvent* e) override
    {
        QDialog::showEvent(e);
        setFocus();
    }

private:
    void handleKey(QKeyEvent* ke)
    {
        if (ke->isAutoRepeat())
            return;
        int key = ke->key();
        Qt::KeyboardModifiers mods = ke->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier |
                                                        Qt::AltModifier | Qt::MetaModifier);
        if (key == 0 || key == Qt::Key_unknown)
            return;
        if (key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt ||
            key == Qt::Key_Meta || key == Qt::Key_AltGr) {
            // Modifier alone: show it as a preview, don't record yet.
            QString s = QKeySequence(QKeyCombination(mods, Qt::Key(0))).toString(QKeySequence::NativeText);
            m_display->setText(s.isEmpty() ? QString() : QString(s + QStringLiteral("...")));
            return;
        }
        if (key == Qt::Key_Backtab) {
            key = Qt::Key_Tab;
            mods |= Qt::ShiftModifier;
        }
        m_seq = QKeySequence(QKeyCombination(mods, static_cast<Qt::Key>(key)));
        m_display->setText(m_seq.toString(QKeySequence::NativeText));
        m_ok->setEnabled(true);
    }

    QLabel* m_display = nullptr;
    QPushButton* m_ok = nullptr;
    QKeySequence m_seq;
};

QString seqText(const QKeySequence& s)
{
    return s.toString(QKeySequence::NativeText);
}

} // namespace

ConfigureHotkeys::ConfigureHotkeys(QWidget* parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::ClickFocus);
    for (int i = 0; i < kHotkeyCount; ++i)
        m_seqs[i] = hotkeySequence(static_cast<Hotkey>(i));

    auto* root = new QVBoxLayout(this);
    root->addWidget(new QLabel(tr("Double-click on a binding to change it."), this));

    m_model = new QStandardItemModel(this);
    m_model->setColumnCount(2);
    m_model->setHorizontalHeaderLabels({tr("Action"), tr("Hotkey")});

    m_view = new QTreeView(this);
    m_view->setModel(m_model);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    m_view->setAlternatingRowColors(true);
    root->addWidget(m_view, 1);

    auto* bottom = new QHBoxLayout;
    bottom->addStretch(1);
    auto* clearAllButton = new QPushButton(tr("Clear All"), this);
    auto* restoreButton = new QPushButton(tr("Restore Defaults"), this);
    bottom->addWidget(clearAllButton);
    bottom->addWidget(restoreButton);
    root->addLayout(bottom);

    connect(m_view, &QTreeView::doubleClicked, this, &ConfigureHotkeys::configure);
    connect(m_view, &QTreeView::customContextMenuRequested, this, &ConfigureHotkeys::showContextMenu);
    connect(clearAllButton, &QPushButton::clicked, this, &ConfigureHotkeys::clearAll);
    connect(restoreButton, &QPushButton::clicked, this, &ConfigureHotkeys::restoreDefaults);

    populate();
}

ConfigureHotkeys::~ConfigureHotkeys() = default;

void ConfigureHotkeys::populate()
{
    m_model->removeRows(0, m_model->rowCount());
    m_group = new QStandardItem(tr("Main Window"));
    m_group->setEditable(false);
    for (int i = 0; i < kHotkeyCount; ++i) {
        auto* action = new QStandardItem(hotkeyLabel(static_cast<Hotkey>(i)));
        auto* keyseq = new QStandardItem(seqText(m_seqs[i]));
        action->setEditable(false);
        keyseq->setEditable(false);
        action->setData(i, kHotkeyRole);
        keyseq->setData(i, kHotkeyRole);
        m_group->appendRow({action, keyseq});
    }
    m_model->appendRow(m_group);
    m_view->expandAll();
    m_view->setColumnWidth(kActionColumn, 300);
    m_view->resizeColumnToContents(kHotkeyColumn);
}

void ConfigureHotkeys::refreshRow(int hotkey)
{
    if (!m_group || hotkey < 0 || hotkey >= m_group->rowCount())
        return;
    if (QStandardItem* item = m_group->child(hotkey, kHotkeyColumn))
        item->setText(seqText(m_seqs[hotkey]));
}

int ConfigureHotkeys::hotkeyFromIndex(const QModelIndex& index) const
{
    if (!index.isValid() || !index.parent().isValid())
        return -1;
    const QVariant v = index.sibling(index.row(), kActionColumn).data(kHotkeyRole);
    if (!v.isValid())
        return -1;
    const int h = v.toInt();
    return (h >= 0 && h < kHotkeyCount) ? h : -1;
}

int ConfigureHotkeys::findConflict(const QKeySequence& seq, int except) const
{
    if (seq.isEmpty())
        return -1;
    for (int i = 0; i < kHotkeyCount; ++i)
        if (i != except && m_seqs[i] == seq)
            return i;
    return -1;
}

bool ConfigureHotkeys::resolveConflicts(int hotkey, const QKeySequence& seq)
{
    // Fixed menu shortcuts: Ctrl+Shift+1..0 select a save-state slot.
    const QKeyCombination c = seq[0];
    if (c.keyboardModifiers() == (Qt::ControlModifier | Qt::ShiftModifier) &&
        c.key() >= Qt::Key_0 && c.key() <= Qt::Key_9) {
        QMessageBox::warning(this, tr("Reserved Key Combination"),
                             tr("%1 is reserved for selecting a save state slot.").arg(seqText(seq)));
        return false;
    }

    const int other = findConflict(seq, hotkey);
    if (other >= 0) {
        const auto answer = QMessageBox::information(
            this, tr("Combination Already Bound"),
            tr("This key combination is already bound to the '%1' action.\n\n"
               "Do you want to clear it there and use it for '%2' instead?")
                .arg(hotkeyLabel(static_cast<Hotkey>(other)), hotkeyLabel(static_cast<Hotkey>(hotkey))),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (answer != QMessageBox::Yes)
            return false;
        m_seqs[other] = QKeySequence();
        refreshRow(other);
    }

    // A plain key that's also a DS button in the current controller profile.
    if (seq.count() == 1 && c.keyboardModifiers() == Qt::NoModifier) {
        const Profile p = Profiles::loadCurrent();
        for (int k = 0; k < kDSKeyCount; ++k) {
            if (p.keys[k].type == Binding::Key && p.keys[k].code == static_cast<int>(c.key())) {
                const auto answer = QMessageBox::question(
                    this, tr("Key Already Bound"),
                    tr("%1 is also the '%2' button in the controller profile '%3'.\n\nUse it anyway?")
                        .arg(seqText(seq), dsKeyLabel(static_cast<DSKey>(k)), p.name),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
                if (answer != QMessageBox::Yes)
                    return false;
                break;
            }
        }
    }
    return true;
}

void ConfigureHotkeys::configure(const QModelIndex& index)
{
    const int hotkey = hotkeyFromIndex(index);
    if (hotkey < 0)
        return;

    HotkeyCaptureDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QKeySequence seq = dialog.sequence();
    if (seq.isEmpty() || seq == m_seqs[hotkey])
        return;
    if (!resolveConflicts(hotkey, seq))
        return;
    m_seqs[hotkey] = seq;
    refreshRow(hotkey);
}

void ConfigureHotkeys::showContextMenu(const QPoint& pos)
{
    const int hotkey = hotkeyFromIndex(m_view->indexAt(pos));
    if (hotkey < 0)
        return;

    QMenu menu(this);
    QAction* restore = menu.addAction(tr("Restore Default"));
    QAction* clear = menu.addAction(tr("Clear"));
    QAction* chosen = menu.exec(m_view->viewport()->mapToGlobal(pos));

    if (chosen == restore) {
        const QKeySequence def = defaultHotkey(static_cast<Hotkey>(hotkey));
        const int other = findConflict(def, hotkey);
        if (other >= 0) {
            QMessageBox::warning(this, tr("Failed to Restore"),
                                 tr("Unable to restore the default binding for this hotkey, as it's "
                                    "already in use by '%1'.")
                                     .arg(hotkeyLabel(static_cast<Hotkey>(other))));
            return;
        }
        m_seqs[hotkey] = def;
        refreshRow(hotkey);
    } else if (chosen == clear) {
        m_seqs[hotkey] = QKeySequence();
        refreshRow(hotkey);
    }
}

void ConfigureHotkeys::restoreDefaults()
{
    for (int i = 0; i < kHotkeyCount; ++i) {
        m_seqs[i] = defaultHotkey(static_cast<Hotkey>(i));
        refreshRow(i);
    }
}

void ConfigureHotkeys::clearAll()
{
    for (int i = 0; i < kHotkeyCount; ++i) {
        m_seqs[i] = QKeySequence();
        refreshRow(i);
    }
}

void ConfigureHotkeys::applyConfiguration()
{
    for (int i = 0; i < kHotkeyCount; ++i)
        setHotkeySequence(static_cast<Hotkey>(i), m_seqs[i]);
}

} // namespace Sunny
