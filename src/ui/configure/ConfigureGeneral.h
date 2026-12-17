#pragma once
#include <QWidget>

class QCheckBox;
class QComboBox;
class QSlider;
class QSpinBox;

namespace Sunny {

class ConfigureGeneral : public QWidget {
    Q_OBJECT
public:
    explicit ConfigureGeneral(QWidget* parent = nullptr);
    void applyConfiguration();
    void setConfiguration(); // (re)load widgets from Settings

signals:
    // User confirmed "Reset All Settings"; the dialog handles it.
    void resetAllRequested();

private:
    QCheckBox* m_limitSpeed;
    QSlider* m_speedSlider;
    QSpinBox* m_speedSpin;
    QSlider* m_turboSlider;
    QSpinBox* m_turboSpin;
    QComboBox* m_turboMode;
    QCheckBox* m_jit;
    QCheckBox* m_threaded;
    QCheckBox* m_saveNextToRom;
};

} // namespace Sunny
