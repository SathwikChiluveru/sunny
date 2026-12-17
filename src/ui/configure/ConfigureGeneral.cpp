#include "ui/configure/ConfigureGeneral.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include "app/Settings.h"

namespace Sunny {

namespace {

QVariant get(const char* key, const QVariant& def)
{
    return Settings::get().value(QString::fromLatin1(key), def);
}

void set(const char* key, const QVariant& v)
{
    Settings::get().setValue(QString::fromLatin1(key), v);
}

// A slider + "%" spin box kept in sync, like Azahar's emulation speed control.
void makePercentControl(QWidget* parent, QSlider*& slider, QSpinBox*& spin)
{
    slider = new QSlider(Qt::Horizontal, parent);
    slider->setRange(1, 1000);
    slider->setSingleStep(5);
    slider->setPageStep(50);
    spin = new QSpinBox(parent);
    spin->setRange(1, 1000);
    spin->setSuffix(QStringLiteral("%"));
    spin->setMinimumWidth(80);
    QObject::connect(slider, &QSlider::valueChanged, spin, &QSpinBox::setValue);
    QObject::connect(spin, qOverload<int>(&QSpinBox::valueChanged), slider, &QSlider::setValue);
}

} // namespace

ConfigureGeneral::ConfigureGeneral(QWidget* parent) : QWidget(parent)
{
    auto* root = new QVBoxLayout(this);

    // ---- Emulation speed ----
    auto* speedBox = new QGroupBox(tr("Emulation Speed"), this);
    auto* sg = new QGridLayout(speedBox);

    m_limitSpeed = new QCheckBox(tr("Limit speed to"), speedBox);
    m_limitSpeed->setToolTip(tr("Caps emulation speed to the given percentage of a real DS. "
                                "Toggle at any time with the Limit Speed hotkey."));
    makePercentControl(speedBox, m_speedSlider, m_speedSpin);
    sg->addWidget(m_limitSpeed, 0, 0);
    sg->addWidget(m_speedSlider, 0, 1);
    sg->addWidget(m_speedSpin, 0, 2);

    auto* turboLabel = new QLabel(tr("Turbo speed:"), speedBox);
    makePercentControl(speedBox, m_turboSlider, m_turboSpin);
    m_turboSlider->setToolTip(tr("Speed used while the Turbo hotkey is active."));
    sg->addWidget(turboLabel, 1, 0);
    sg->addWidget(m_turboSlider, 1, 1);
    sg->addWidget(m_turboSpin, 1, 2);

    auto* modeLabel = new QLabel(tr("Turbo hotkey mode:"), speedBox);
    m_turboMode = new QComboBox(speedBox);
    m_turboMode->addItem(tr("Hold"));
    m_turboMode->addItem(tr("Toggle"));
    sg->addWidget(modeLabel, 2, 0);
    sg->addWidget(m_turboMode, 2, 1, 1, 2);
    sg->setColumnStretch(1, 1);

    connect(m_limitSpeed, &QCheckBox::toggled, m_speedSlider, &QWidget::setEnabled);
    connect(m_limitSpeed, &QCheckBox::toggled, m_speedSpin, &QWidget::setEnabled);
    root->addWidget(speedBox);

    // ---- Performance ----
    auto* perfBox = new QGroupBox(tr("Performance"), this);
    auto* pv = new QVBoxLayout(perfBox);
    m_jit = new QCheckBox(tr("Use JIT recompiler"), perfBox);
    m_jit->setToolTip(tr("Much faster on x86-64. Disable only to troubleshoot a game."));
    m_threaded = new QCheckBox(tr("Use threaded renderer"), perfBox);
    m_threaded->setToolTip(tr("Renders 3D graphics on a separate thread."));
    auto* note = new QLabel(tr("Changes to these options take effect when the game is restarted."), perfBox);
    note->setWordWrap(true);
    QFont f = note->font();
    f.setItalic(true);
    note->setFont(f);
    pv->addWidget(m_jit);
    pv->addWidget(m_threaded);
    pv->addWidget(note);
    root->addWidget(perfBox);

    // ---- Saves ----
    auto* saveBox = new QGroupBox(tr("Saves"), this);
    auto* sv = new QVBoxLayout(saveBox);
    m_saveNextToRom = new QCheckBox(tr("Store save files next to ROMs"), saveBox);
    m_saveNextToRom->setToolTip(tr("When disabled, save files are kept in the Sunny user folder."));
    sv->addWidget(m_saveNextToRom);
    root->addWidget(saveBox);

    root->addStretch(1);

    // ---- Reset ----
    auto* resetRow = new QHBoxLayout();
    auto* reset = new QPushButton(tr("Reset All Settings"), this);
    resetRow->addWidget(reset);
    resetRow->addStretch(1);
    root->addLayout(resetRow);
    connect(reset, &QPushButton::clicked, this, [this] {
        const auto answer = QMessageBox::question(
            this, tr("Sunny"),
            tr("This will reset all emulation, graphics, audio and hotkey settings to their "
               "defaults. Game folders, controller profiles and play time are kept.\n\n"
               "Are you sure you want to continue?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer == QMessageBox::Yes)
            emit resetAllRequested();
    });

    setConfiguration();
}

void ConfigureGeneral::setConfiguration()
{
    const bool limit = get(Keys::SpeedLimitEnabled, true).toBool();
    m_limitSpeed->setChecked(limit);
    m_speedSpin->setValue(get(Keys::SpeedLimitPercent, 100).toInt());
    m_speedSlider->setEnabled(limit);
    m_speedSpin->setEnabled(limit);
    m_turboSpin->setValue(get(Keys::TurboPercent, 400).toInt());
    m_turboMode->setCurrentIndex(get(Keys::TurboIsToggle, false).toBool() ? 1 : 0);
    m_jit->setChecked(get(Keys::JitEnabled, true).toBool());
    m_threaded->setChecked(get(Keys::ThreadedRenderer, true).toBool());
    m_saveNextToRom->setChecked(get(Keys::SaveNextToRom, true).toBool());
}

void ConfigureGeneral::applyConfiguration()
{
    set(Keys::SpeedLimitEnabled, m_limitSpeed->isChecked());
    set(Keys::SpeedLimitPercent, m_speedSpin->value());
    set(Keys::TurboPercent, m_turboSpin->value());
    set(Keys::TurboIsToggle, m_turboMode->currentIndex() == 1);
    set(Keys::JitEnabled, m_jit->isChecked());
    set(Keys::ThreadedRenderer, m_threaded->isChecked());
    set(Keys::SaveNextToRom, m_saveNextToRom->isChecked());
}

} // namespace Sunny
