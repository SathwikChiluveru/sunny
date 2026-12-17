#include "ui/configure/ConfigureControls.h"

#include "input/Hotkeys.h"
#include "input/InputManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

namespace Sunny {

namespace {
constexpr int kCaptureTimeoutMs = 4000;
constexpr int kBindButtonMinWidth = 96;

int slotOf(DSKey k) { return static_cast<int>(k); }
} // namespace

ConfigureControls::ConfigureControls(InputManager* input, QWidget* parent)
    : QWidget(parent), m_input(input)
{
    const QStringList names = Profiles::names();
    for (const QString& n : names)
        m_profiles.push_back(Profile::load(n));
    m_current = qMax(0, int(names.indexOf(Profiles::current())));

    m_captureTimer = new QTimer(this);
    m_captureTimer->setSingleShot(true);
    connect(m_captureTimer, &QTimer::timeout, this, &ConfigureControls::cancelCapture);

    buildUi();

    if (m_input) {
        connect(m_input, &InputManager::padsChanged, this, &ConfigureControls::refreshDevices);
        connect(m_input, &InputManager::padInputCaptured, this, [this](const Binding& b) {
            if (m_captureSlot >= 0 && m_captureCol == ColPad)
                finishCapture(b);
        });
    }

    refreshProfileCombo();
    refreshFromProfile();
}

ConfigureControls::~ConfigureControls()
{
    if (m_captureSlot >= 0)
        endCapture();
}

// ---------------------------------------------------------------- UI

QPushButton* ConfigureControls::makeBindButton(int slot, Column col)
{
    auto* b = new QPushButton(this);
    b->setMinimumWidth(kBindButtonMinWidth);
    b->setContextMenuPolicy(Qt::CustomContextMenu);
    b->setToolTip(col == ColKey ? tr("Click, then press a key. Right-click for more options.")
                                : tr("Click, then press a controller button or move a stick. Right-click for more options."));
    connect(b, &QPushButton::clicked, this, [this, slot, col] { startCapture(slot, col); });
    connect(b, &QPushButton::customContextMenuRequested, this, [this, slot, col, b](const QPoint& pos) {
        showContextMenu(slot, col, b->mapToGlobal(pos));
    });
    return b;
}

void ConfigureControls::addRow(QGridLayout* grid, int gridRow, int slot, const QString& label)
{
    grid->addWidget(new QLabel(label, this), gridRow, 0);
    if (slot == SlotTurbo) {
        m_turboKeyButton = new QPushButton(this);
        m_turboKeyButton->setMinimumWidth(kBindButtonMinWidth);
        m_turboKeyButton->setEnabled(false);
        m_turboKeyButton->setToolTip(tr("The keyboard Turbo key is set in the Hotkeys tab."));
        grid->addWidget(m_turboKeyButton, gridRow, 1);
    } else {
        m_rows[slot].key = makeBindButton(slot, ColKey);
        grid->addWidget(m_rows[slot].key, gridRow, 1);
    }
    m_rows[slot].pad = makeBindButton(slot, ColPad);
    grid->addWidget(m_rows[slot].pad, gridRow, 2);
}

static QGridLayout* makeGroupGrid(QGroupBox* box, QWidget* owner)
{
    auto* grid = new QGridLayout(box);
    auto* kb = new QLabel(QObject::tr("Keyboard"), owner);
    auto* pad = new QLabel(QObject::tr("Controller"), owner);
    kb->setAlignment(Qt::AlignCenter);
    pad->setAlignment(Qt::AlignCenter);
    QFont f = kb->font();
    f.setPointSizeF(f.pointSizeF() * 0.9);
    kb->setFont(f);
    pad->setFont(f);
    kb->setEnabled(false);   // dimmed header
    pad->setEnabled(false);
    grid->addWidget(kb, 0, 1);
    grid->addWidget(pad, 0, 2);
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    return grid;
}

void ConfigureControls::buildUi()
{
    auto* root = new QVBoxLayout(this);

    // Profile row
    auto* profileRow = new QHBoxLayout;
    profileRow->addWidget(new QLabel(tr("Profile"), this));
    m_profileCombo = new QComboBox(this);
    m_profileCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    profileRow->addWidget(m_profileCombo, 1);
    m_newButton = new QPushButton(tr("New"), this);
    m_deleteButton = new QPushButton(tr("Delete"), this);
    m_renameButton = new QPushButton(tr("Rename"), this);
    profileRow->addWidget(m_newButton);
    profileRow->addWidget(m_deleteButton);
    profileRow->addWidget(m_renameButton);
    root->addLayout(profileRow);

    connect(m_profileCombo, &QComboBox::currentIndexChanged, this, &ConfigureControls::onProfileSelected);
    connect(m_newButton, &QPushButton::clicked, this, &ConfigureControls::newProfile);
    connect(m_deleteButton, &QPushButton::clicked, this, &ConfigureControls::deleteProfile);
    connect(m_renameButton, &QPushButton::clicked, this, &ConfigureControls::renameProfile);

    // Device row
    auto* deviceRow = new QHBoxLayout;
    deviceRow->addWidget(new QLabel(tr("Input Device:"), this));
    m_deviceCombo = new QComboBox(this);
    m_deviceCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    deviceRow->addWidget(m_deviceCombo, 1);
    root->addLayout(deviceRow);
    connect(m_deviceCombo, &QComboBox::currentIndexChanged, this, [this](int i) {
        if (m_updating || i < 0)
            return;
        cur().device = m_deviceCombo->itemData(i).toString();
    });

    // Button groups (2 x 2)
    auto* groups = new QGridLayout;

    auto* face = new QGroupBox(tr("Face Buttons"), this);
    {
        QGridLayout* g = makeGroupGrid(face, this);
        addRow(g, 1, slotOf(DSKey::A), tr("A:"));
        addRow(g, 2, slotOf(DSKey::B), tr("B:"));
        addRow(g, 3, slotOf(DSKey::X), tr("X:"));
        addRow(g, 4, slotOf(DSKey::Y), tr("Y:"));
        g->setRowStretch(5, 1);
    }
    auto* dpad = new QGroupBox(tr("Directional Pad"), this);
    {
        QGridLayout* g = makeGroupGrid(dpad, this);
        addRow(g, 1, slotOf(DSKey::Up), tr("Up:"));
        addRow(g, 2, slotOf(DSKey::Down), tr("Down:"));
        addRow(g, 3, slotOf(DSKey::Left), tr("Left:"));
        addRow(g, 4, slotOf(DSKey::Right), tr("Right:"));
        m_stickDpad = new QCheckBox(tr("Use left stick as D-Pad"), this);
        g->addWidget(m_stickDpad, 5, 0, 1, 3);
        m_deadzoneLabel = new QLabel(this);
        g->addWidget(m_deadzoneLabel, 6, 0, 1, 3);
        m_deadzoneSlider = new QSlider(Qt::Horizontal, this);
        m_deadzoneSlider->setRange(0, 90);
        m_deadzoneSlider->setToolTip(tr("How far a stick or trigger must move before it counts as pressed."));
        g->addWidget(m_deadzoneSlider, 7, 0, 1, 3);
        g->setRowStretch(8, 1);

        connect(m_stickDpad, &QCheckBox::toggled, this, [this](bool on) {
            if (!m_updating)
                cur().stickAsDpad = on;
        });
        connect(m_deadzoneSlider, &QSlider::valueChanged, this, [this](int v) {
            if (!m_updating)
                cur().deadzone = v;
            updateDeadzoneLabel();
        });
    }
    auto* shoulder = new QGroupBox(tr("Shoulder Buttons"), this);
    {
        QGridLayout* g = makeGroupGrid(shoulder, this);
        addRow(g, 1, slotOf(DSKey::L), tr("L:"));
        addRow(g, 2, slotOf(DSKey::R), tr("R:"));
        g->setRowStretch(3, 1);
    }
    auto* misc = new QGroupBox(tr("Misc."), this);
    {
        QGridLayout* g = makeGroupGrid(misc, this);
        addRow(g, 1, slotOf(DSKey::Start), tr("Start:"));
        addRow(g, 2, slotOf(DSKey::Select), tr("Select:"));
        addRow(g, 3, SlotTurbo, tr("Turbo:"));
        addRow(g, 4, SlotTouch, tr("Touch:"));

        auto* pointRow = new QHBoxLayout;
        pointRow->addWidget(new QLabel(tr("Touch point  X:"), this));
        m_touchX = new QSpinBox(this);
        m_touchX->setRange(0, 255);
        pointRow->addWidget(m_touchX);
        pointRow->addWidget(new QLabel(tr("Y:"), this));
        m_touchY = new QSpinBox(this);
        m_touchY->setRange(0, 191);
        pointRow->addWidget(m_touchY);
        pointRow->addStretch(1);
        g->addLayout(pointRow, 5, 0, 1, 3);
        g->setRowStretch(6, 1);

        m_touchX->setToolTip(tr("Bottom-screen position (0-255) touched while the Touch input is held."));
        m_touchY->setToolTip(tr("Bottom-screen position (0-191) touched while the Touch input is held."));
        connect(m_touchX, &QSpinBox::valueChanged, this, [this](int v) {
            if (!m_updating)
                cur().touchPoint.setX(v);
        });
        connect(m_touchY, &QSpinBox::valueChanged, this, [this](int v) {
            if (!m_updating)
                cur().touchPoint.setY(v);
        });
    }

    groups->addWidget(face, 0, 0);
    groups->addWidget(dpad, 0, 1);
    groups->addWidget(shoulder, 1, 0);
    groups->addWidget(misc, 1, 1);
    groups->setColumnStretch(0, 1);
    groups->setColumnStretch(1, 1);
    root->addLayout(groups);
    root->addStretch(1);

    // Bottom row
    auto* bottom = new QHBoxLayout;
    bottom->addStretch(1);
    auto* clearAllButton = new QPushButton(tr("Clear All"), this);
    auto* restoreButton = new QPushButton(tr("Restore Defaults"), this);
    bottom->addWidget(clearAllButton);
    bottom->addWidget(restoreButton);
    root->addLayout(bottom);
    connect(clearAllButton, &QPushButton::clicked, this, &ConfigureControls::clearAll);
    connect(restoreButton, &QPushButton::clicked, this, &ConfigureControls::restoreDefaults);
}

// ---------------------------------------------------------------- slots/bindings

Binding& ConfigureControls::slotBinding(int slot, Column col)
{
    Profile& p = cur();
    if (slot >= 0 && slot < kDSKeyCount)
        return col == ColKey ? p.keys[slot] : p.pad[slot];
    if (slot == SlotTouch)
        return col == ColKey ? p.touchKey : p.touchPad;
    // SlotTurbo: only the controller column is stored per profile.
    return p.turboPad;
}

Binding ConfigureControls::slotDefault(int slot, Column col) const
{
    if (slot >= 0 && slot < kDSKeyCount)
        return col == ColKey ? Profile::defaultKey(static_cast<DSKey>(slot)) : Profile::defaultPad(static_cast<DSKey>(slot));
    return {};
}

QString ConfigureControls::slotLabel(int slot) const
{
    if (slot >= 0 && slot < kDSKeyCount)
        return dsKeyLabel(static_cast<DSKey>(slot));
    if (slot == SlotTouch)
        return tr("Touch");
    return tr("Turbo");
}

QPushButton* ConfigureControls::slotButton(int slot, Column col) const
{
    if (slot < 0 || slot >= SlotCount)
        return nullptr;
    return col == ColKey ? m_rows[slot].key : m_rows[slot].pad;
}

// ---------------------------------------------------------------- refresh

void ConfigureControls::refreshProfileCombo()
{
    m_updating = true;
    m_profileCombo->clear();
    for (const Profile& p : m_profiles)
        m_profileCombo->addItem(p.name);
    m_profileCombo->setCurrentIndex(m_current);
    m_updating = false;
    m_deleteButton->setEnabled(m_profiles.size() > 1);
}

void ConfigureControls::refreshFromProfile()
{
    m_updating = true;
    const Profile& p = cur();
    m_stickDpad->setChecked(p.stickAsDpad);
    m_deadzoneSlider->setValue(p.deadzone);
    m_touchX->setValue(p.touchPoint.x());
    m_touchY->setValue(p.touchPoint.y());
    m_updating = false;
    updateDeadzoneLabel();
    refreshDevices();
    refreshButtons();
}

void ConfigureControls::refreshButtons()
{
    for (int slot = 0; slot < SlotCount; ++slot) {
        for (Column col : {ColKey, ColPad}) {
            QPushButton* b = slotButton(slot, col);
            if (!b || (slot == m_captureSlot && col == m_captureCol))
                continue;
            b->setText(slotBinding(slot, col).displayName());
        }
    }
    if (m_turboKeyButton) {
        const QKeySequence seq = hotkeySequence(Hotkey::Turbo);
        m_turboKeyButton->setText(seq.isEmpty() ? tr("[not set]") : seq.toString(QKeySequence::NativeText));
    }
}

void ConfigureControls::refreshDevices()
{
    m_updating = true;
    const QString want = cur().device;
    m_deviceCombo->clear();
    m_deviceCombo->addItem(tr("Any connected controller"), QString());
    m_deviceCombo->addItem(tr("Keyboard only"), QStringLiteral("none"));

    QStringList names, guids;
    if (m_input) {
        names = m_input->connectedPads();
        guids = m_input->connectedPadGuids();
    }
    QStringList seen;
    for (int i = 0; i < names.size() && i < guids.size(); ++i) {
        if (guids[i].isEmpty() || seen.contains(guids[i]))
            continue;
        seen << guids[i];
        m_deviceCombo->addItem(names[i], guids[i]);
    }

    int idx = m_deviceCombo->findData(want);
    if (idx < 0) {
        m_deviceCombo->addItem(tr("Controller %1 (not connected)").arg(want.left(8)), want);
        idx = m_deviceCombo->count() - 1;
    }
    m_deviceCombo->setCurrentIndex(idx);
    m_updating = false;
}

void ConfigureControls::updateDeadzoneLabel()
{
    m_deadzoneLabel->setText(tr("Deadzone: %1%").arg(m_deadzoneSlider->value()));
}

// ---------------------------------------------------------------- capture

void ConfigureControls::startCapture(int slot, Column col)
{
    if (m_captureSlot >= 0)
        cancelCapture();
    QPushButton* b = slotButton(slot, col);
    if (!b)
        return;

    m_captureSlot = slot;
    m_captureCol = col;
    b->setText(col == ColKey ? tr("[press key]") : tr("[press button]"));

    // Keyboard is grabbed in both modes so Esc cancels; mouse so a click elsewhere cancels.
    grabKeyboard();
    grabMouse();
    if (col == ColPad && m_input)
        m_input->beginPadCapture();
    m_captureTimer->start(kCaptureTimeoutMs);
}

void ConfigureControls::endCapture()
{
    m_captureTimer->stop();
    if (m_captureCol == ColPad && m_input)
        m_input->endPadCapture();
    releaseKeyboard();
    releaseMouse();
    m_captureSlot = -1;
}

void ConfigureControls::cancelCapture()
{
    if (m_captureSlot < 0)
        return;
    endCapture();
    refreshButtons();
}

void ConfigureControls::finishCapture(const Binding& b)
{
    if (m_captureSlot < 0)
        return;
    const int slot = m_captureSlot;
    const Column col = m_captureCol;
    endCapture();
    assignBinding(slot, col, b);
}

void ConfigureControls::assignBinding(int slot, Column col, const Binding& b)
{
    if (!b.isNone()) {
        // Look for another input in the same column already using this binding.
        for (int other = 0; other < SlotCount; ++other) {
            if (other == slot || (other == SlotTurbo && col == ColKey))
                continue;
            Binding& ob = slotBinding(other, col);
            if (ob != b)
                continue;
            const auto answer = QMessageBox::question(
                this, tr("Key Already Bound"),
                tr("%1 is already bound to the '%2' input.\n\nBind it to '%3' instead?")
                    .arg(b.displayName(), slotLabel(other), slotLabel(slot)),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
            if (answer != QMessageBox::Yes) {
                refreshButtons();
                return;
            }
            ob = Binding{};
        }
    }
    slotBinding(slot, col) = b;
    refreshButtons();
}

bool ConfigureControls::event(QEvent* e)
{
    if (m_captureSlot >= 0) {
        switch (e->type()) {
        case QEvent::ShortcutOverride:
            // Keep dialog/menu shortcuts from firing while a key is being captured.
            e->accept();
            return true;
        case QEvent::KeyPress: {
            auto* ke = static_cast<QKeyEvent*>(e);
            if (ke->isAutoRepeat())
                return true;
            if (ke->key() == Qt::Key_Escape) {
                cancelCapture();
                return true;
            }
            if (m_captureCol == ColKey) {
                const int code = Binding::keyCodeFromEvent(ke);
                if (code != 0)
                    finishCapture(Binding::key(code));
            }
            return true;
        }
        case QEvent::KeyRelease:
            return true;
        default:
            break;
        }
    }
    return QWidget::event(e);
}

void ConfigureControls::mousePressEvent(QMouseEvent* e)
{
    if (m_captureSlot >= 0) {
        cancelCapture();
        e->accept();
        return;
    }
    QWidget::mousePressEvent(e);
}

void ConfigureControls::hideEvent(QHideEvent* e)
{
    cancelCapture();
    QWidget::hideEvent(e);
}

void ConfigureControls::showContextMenu(int slot, Column col, const QPoint& globalPos)
{
    if (m_captureSlot >= 0)
        cancelCapture();
    QMenu menu(this);
    QAction* clear = menu.addAction(tr("Clear"));
    QAction* restore = menu.addAction(tr("Restore Default"));
    QAction* chosen = menu.exec(globalPos);
    if (chosen == clear) {
        slotBinding(slot, col) = Binding{};
        refreshButtons();
    } else if (chosen == restore) {
        assignBinding(slot, col, slotDefault(slot, col));
    }
}

// ---------------------------------------------------------------- profiles

void ConfigureControls::onProfileSelected(int index)
{
    if (m_updating || index < 0 || index >= m_profiles.size())
        return;
    cancelCapture();
    m_current = index;
    refreshFromProfile();
}

static bool nameTaken(const QVector<Profile>& list, const QString& name, int except = -1)
{
    for (int i = 0; i < list.size(); ++i)
        if (i != except && list[i].name.compare(name, Qt::CaseInsensitive) == 0)
            return true;
    return false;
}

void ConfigureControls::newProfile()
{
    cancelCapture();
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("New Profile"), tr("Enter the name for the new profile."),
                                               QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    if (!Profiles::isValidName(name)) {
        QMessageBox::warning(this, tr("Invalid Name"), tr("Profile names can't contain '/' or '\\'."));
        return;
    }
    if (nameTaken(m_profiles, name)) {
        QMessageBox::warning(this, tr("Duplicate Name"), tr("A profile named '%1' already exists.").arg(name));
        return;
    }
    Profile p = cur(); // start from the current bindings, as Azahar does
    p.name = name;
    m_profiles.push_back(p);
    m_current = int(m_profiles.size()) - 1;
    refreshProfileCombo();
    refreshFromProfile();
}

void ConfigureControls::deleteProfile()
{
    cancelCapture();
    if (m_profiles.size() <= 1)
        return;
    m_profiles.removeAt(m_current);
    m_current = qBound(0, m_current, int(m_profiles.size()) - 1);
    refreshProfileCombo();
    refreshFromProfile();
}

void ConfigureControls::renameProfile()
{
    cancelCapture();
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Rename Profile"), tr("New name:"),
                                               QLineEdit::Normal, cur().name, &ok).trimmed();
    if (!ok || name.isEmpty() || name == cur().name)
        return;
    if (!Profiles::isValidName(name)) {
        QMessageBox::warning(this, tr("Invalid Name"), tr("Profile names can't contain '/' or '\\'."));
        return;
    }
    if (nameTaken(m_profiles, name, m_current)) {
        QMessageBox::warning(this, tr("Duplicate Name"), tr("A profile named '%1' already exists.").arg(name));
        return;
    }
    cur().name = name;
    refreshProfileCombo();
}

void ConfigureControls::restoreDefaults()
{
    cancelCapture();
    const Profile d = Profile::defaults(cur().name);
    Profile& p = cur();
    p.keys = d.keys;
    p.pad = d.pad;
    p.touchKey = d.touchKey;
    p.touchPad = d.touchPad;
    p.touchPoint = d.touchPoint;
    p.turboPad = d.turboPad;
    p.deadzone = d.deadzone;
    p.stickAsDpad = d.stickAsDpad;
    // device choice is kept
    refreshFromProfile();
}

void ConfigureControls::clearAll()
{
    cancelCapture();
    Profile& p = cur();
    p.keys.fill(Binding{});
    p.pad.fill(Binding{});
    p.touchKey = {};
    p.touchPad = {};
    p.turboPad = {};
    refreshButtons();
}

// ---------------------------------------------------------------- apply

void ConfigureControls::applyConfiguration()
{
    cancelCapture();
    QStringList names;
    for (const Profile& p : m_profiles) {
        names << p.name;
        p.save();
    }
    Profiles::setNames(names);
    Profiles::setCurrent(cur().name);
    if (m_input)
        m_input->reloadBindings();
}

} // namespace Sunny
