#pragma once
#include <QWidget>

class QCheckBox;
class QComboBox;
class QSpinBox;

namespace Sunny {

class ConfigureGraphics : public QWidget {
    Q_OBJECT
public:
    explicit ConfigureGraphics(QWidget* parent = nullptr);
    void applyConfiguration();
    void setConfiguration();

private:
    void updateEnabled();

    QComboBox* m_layout;
    QCheckBox* m_swap;
    QComboBox* m_rotation;
    QSpinBox* m_largeRatio;
    QCheckBox* m_integer;
    QCheckBox* m_linear;
};

} // namespace Sunny
