#pragma once
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QSlider;

namespace Sunny {

class ConfigureAudio : public QWidget {
    Q_OBJECT
public:
    explicit ConfigureAudio(QWidget* parent = nullptr);
    void applyConfiguration();
    void setConfiguration();

private:
    QSlider* m_volume;
    QLabel* m_volumeLabel;
    QCheckBox* m_mute;
    QComboBox* m_interp;
};

} // namespace Sunny
