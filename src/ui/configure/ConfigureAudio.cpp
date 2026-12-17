#include "ui/configure/ConfigureAudio.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSlider>
#include <QVBoxLayout>
#include <algorithm>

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
} // namespace

ConfigureAudio::ConfigureAudio(QWidget* parent) : QWidget(parent)
{
    auto* root = new QVBoxLayout(this);
    auto* box = new QGroupBox(tr("Audio"), this);
    auto* form = new QFormLayout(box);

    auto* volRow = new QHBoxLayout();
    m_volume = new QSlider(Qt::Horizontal, box);
    m_volume->setRange(0, 100);
    m_volume->setPageStep(10);
    m_volumeLabel = new QLabel(box);
    m_volumeLabel->setMinimumWidth(40);
    m_volumeLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    volRow->addWidget(m_volume, 1);
    volRow->addWidget(m_volumeLabel);
    form->addRow(tr("Volume:"), volRow);
    connect(m_volume, &QSlider::valueChanged, this,
            [this](int v) { m_volumeLabel->setText(QStringLiteral("%1%").arg(v)); });

    m_mute = new QCheckBox(tr("Mute audio"), box);
    form->addRow(QString(), m_mute);
    connect(m_mute, &QCheckBox::toggled, m_volume, [this](bool m) { m_volume->setEnabled(!m); });

    // Order matches melonDS::AudioInterpolation.
    m_interp = new QComboBox(box);
    m_interp->addItem(tr("None"));
    m_interp->addItem(tr("Linear"));
    m_interp->addItem(tr("Cosine"));
    m_interp->addItem(tr("Cubic"));
    m_interp->addItem(tr("Gaussian (SNES)"));
    m_interp->setToolTip(tr("How the DS sound hardware output is resampled. "
                            "Higher quality modes cost slightly more CPU."));
    form->addRow(tr("Interpolation:"), m_interp);

    root->addWidget(box);
    root->addStretch(1);

    setConfiguration();
}

void ConfigureAudio::setConfiguration()
{
    m_volume->setValue(std::clamp(get(Keys::AudioVolume, 100).toInt(), 0, 100));
    m_volumeLabel->setText(QStringLiteral("%1%").arg(m_volume->value()));
    m_mute->setChecked(get(Keys::AudioMuted, false).toBool());
    m_volume->setEnabled(!m_mute->isChecked());
    m_interp->setCurrentIndex(std::clamp(get(Keys::AudioInterp, 0).toInt(), 0, m_interp->count() - 1));
}

void ConfigureAudio::applyConfiguration()
{
    set(Keys::AudioVolume, m_volume->value());
    set(Keys::AudioMuted, m_mute->isChecked());
    set(Keys::AudioInterp, m_interp->currentIndex());
}

} // namespace Sunny
