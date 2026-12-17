#include "ui/configure/ConfigureDialog.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QListWidget>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

#include "app/Settings.h"
#include "input/Hotkeys.h"
#include "ui/configure/ConfigureAudio.h"
#include "ui/configure/ConfigureControls.h"
#include "ui/configure/ConfigureGeneral.h"
#include "ui/configure/ConfigureGraphics.h"
#include "ui/configure/ConfigureHotkeys.h"

namespace Sunny {

namespace {
constexpr const char* kDialogGeometry = "ui/configureGeometry";
constexpr const char* kDialogPage = "ui/configurePage";
} // namespace

ConfigureDialog::ConfigureDialog(InputManager* input, QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("Sunny Configuration"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

    m_list = new QListWidget(this);
    m_list->setMaximumWidth(150);
    m_list->setMinimumWidth(120);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);

    m_stack = new QStackedWidget(this);

    m_general = new ConfigureGeneral(this);
    m_controls = new ConfigureControls(input, this);
    m_hotkeys = new ConfigureHotkeys(this);
    m_graphics = new ConfigureGraphics(this);
    m_audio = new ConfigureAudio(this);

    addPage(tr("General"), m_general);
    addPage(tr("Controls"), m_controls);
    addPage(tr("Hotkeys"), m_hotkeys);
    addPage(tr("Graphics"), m_graphics);
    addPage(tr("Audio"), m_audio);

    connect(m_list, &QListWidget::currentRowChanged, m_stack, &QStackedWidget::setCurrentIndex);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply, this);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        applyConfiguration();
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, this,
            [this] { applyConfiguration(); });

    connect(m_general, &ConfigureGeneral::resetAllRequested, this, [this] {
        resetSettingsToDefaults();
        emit configurationApplied();
        // Close without applying the (now stale) widget values, as Azahar does.
        done(QDialog::Accepted);
    });

    auto* top = new QHBoxLayout();
    top->addWidget(m_list);
    top->addWidget(m_stack, 1);

    auto* root = new QVBoxLayout(this);
    root->addLayout(top, 1);
    root->addWidget(buttons);

    resize(740, 560);
    auto& s = Settings::get();
    const QByteArray geo = s.value(QString::fromLatin1(kDialogGeometry)).toByteArray();
    if (!geo.isEmpty())
        restoreGeometry(geo);
    const int page = s.value(QString::fromLatin1(kDialogPage), 0).toInt();
    m_list->setCurrentRow((page >= 0 && page < m_list->count()) ? page : 0);
}

ConfigureDialog::~ConfigureDialog()
{
    auto& s = Settings::get();
    s.setValue(QString::fromLatin1(kDialogGeometry), saveGeometry());
    s.setValue(QString::fromLatin1(kDialogPage), m_list->currentRow());
    s.sync();
}

void ConfigureDialog::addPage(const QString& name, QWidget* page)
{
    m_list->addItem(name);
    m_stack->addWidget(page);
}

void ConfigureDialog::applyConfiguration()
{
    m_general->applyConfiguration();
    m_controls->applyConfiguration();
    m_hotkeys->applyConfiguration();
    m_graphics->applyConfiguration();
    m_audio->applyConfiguration();
    Settings::get().sync();
    emit configurationApplied();
}

void ConfigureDialog::resetSettingsToDefaults()
{
    auto& s = Settings::get();
    auto set = [&s](const char* k, const QVariant& v) { s.setValue(QString::fromLatin1(k), v); };
    set(Keys::SpeedLimitEnabled, true);
    set(Keys::SpeedLimitPercent, 100);
    set(Keys::TurboPercent, 400);
    set(Keys::TurboIsToggle, false);
    set(Keys::JitEnabled, true);
    set(Keys::ThreadedRenderer, true);
    set(Keys::SaveNextToRom, true);
    set(Keys::AudioVolume, 100);
    set(Keys::AudioMuted, false);
    set(Keys::AudioInterp, 0);
    set(Keys::LayoutMode, 0);
    set(Keys::LayoutSwap, false);
    set(Keys::LayoutRotate, 0);
    set(Keys::LargeScreenRatio, 3);
    set(Keys::IntegerScaling, false);
    set(Keys::LinearFilter, false);
    set(Keys::ShowFilterBar, true);
    set(Keys::ShowStatusBar, true);
    for (int i = 0; i < kHotkeyCount; ++i)
        setHotkeySequence(Hotkey(i), defaultHotkey(Hotkey(i)));
    s.sync();
}

} // namespace Sunny
