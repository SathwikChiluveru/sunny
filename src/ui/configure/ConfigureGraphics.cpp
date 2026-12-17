#include "ui/configure/ConfigureGraphics.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>

#include "app/Settings.h"
#include "ui/Layouts.h"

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
} // namespace

ConfigureGraphics::ConfigureGraphics(QWidget* parent) : QWidget(parent)
{
    auto* root = new QVBoxLayout(this);

    auto* layoutBox = new QGroupBox(tr("Layout"), this);
    auto* form = new QFormLayout(layoutBox);

    m_layout = new QComboBox(layoutBox);
    m_layout->addItem(tr("Default"), int(LayoutMode::Default));
    m_layout->addItem(tr("Single Screen"), int(LayoutMode::Single));
    m_layout->addItem(tr("Large Screen"), int(LayoutMode::Large));
    m_layout->addItem(tr("Side by Side"), int(LayoutMode::SideBySide));
    form->addRow(tr("Screen Layout:"), m_layout);

    m_swap = new QCheckBox(tr("Swap Screens"), layoutBox);
    form->addRow(QString(), m_swap);

    m_rotation = new QComboBox(layoutBox);
    m_rotation->addItem(tr("0\u00B0 (Normal)"));
    m_rotation->addItem(tr("90\u00B0 clockwise"));
    m_rotation->addItem(tr("180\u00B0"));
    m_rotation->addItem(tr("270\u00B0 clockwise"));
    form->addRow(tr("Rotation:"), m_rotation);

    m_largeRatio = new QSpinBox(layoutBox);
    m_largeRatio->setRange(2, 4);
    m_largeRatio->setSuffix(QStringLiteral("x"));
    m_largeRatio->setToolTip(tr("How many times larger the big screen is than the small one "
                                "in the Large Screen layout."));
    form->addRow(tr("Large Screen Proportion:"), m_largeRatio);

    root->addWidget(layoutBox);

    auto* renderBox = new QGroupBox(tr("Rendering"), this);
    auto* rv = new QVBoxLayout(renderBox);
    m_integer = new QCheckBox(tr("Use integer scaling"), renderBox);
    m_integer->setToolTip(tr("Only scale the screens by whole multiples for sharp pixels. "
                             "Leaves black borders around the image."));
    m_linear = new QCheckBox(tr("Enable linear filtering"), renderBox);
    m_linear->setToolTip(tr("Smooths the image when scaled. Disable for crisp pixels."));
    rv->addWidget(m_integer);
    rv->addWidget(m_linear);
    root->addWidget(renderBox);

    root->addStretch(1);

    connect(m_layout, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int) { updateEnabled(); });

    setConfiguration();
}

void ConfigureGraphics::updateEnabled()
{
    m_largeRatio->setEnabled(m_layout->currentData().toInt() == int(LayoutMode::Large));
}

void ConfigureGraphics::setConfiguration()
{
    const int mode = get(Keys::LayoutMode, 0).toInt();
    const int idx = m_layout->findData(mode);
    m_layout->setCurrentIndex(idx >= 0 ? idx : 0);
    m_swap->setChecked(get(Keys::LayoutSwap, false).toBool());
    m_rotation->setCurrentIndex(get(Keys::LayoutRotate, 0).toInt() & 3);
    m_largeRatio->setValue(std::clamp(get(Keys::LargeScreenRatio, 3).toInt(), 2, 4));
    m_integer->setChecked(get(Keys::IntegerScaling, false).toBool());
    m_linear->setChecked(get(Keys::LinearFilter, false).toBool());
    updateEnabled();
}

void ConfigureGraphics::applyConfiguration()
{
    set(Keys::LayoutMode, m_layout->currentData().toInt());
    set(Keys::LayoutSwap, m_swap->isChecked());
    set(Keys::LayoutRotate, m_rotation->currentIndex());
    set(Keys::LargeScreenRatio, m_largeRatio->value());
    set(Keys::IntegerScaling, m_integer->isChecked());
    set(Keys::LinearFilter, m_linear->isChecked());
}

} // namespace Sunny
