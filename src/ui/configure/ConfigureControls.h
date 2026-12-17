#pragma once
// Configure > Controls tab: profiles, per-input keyboard + controller bindings,
// device choice, analog deadzone and the touch-at-point bind.
#include "input/Bindings.h"

#include <QVector>
#include <QWidget>
#include <array>

class QCheckBox;
class QComboBox;
class QGridLayout;
class QHideEvent;
class QMouseEvent;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;
class QTimer;

namespace Sunny {

class InputManager;

class ConfigureControls : public QWidget {
    Q_OBJECT
public:
    ConfigureControls(InputManager* input, QWidget* parent = nullptr);
    ~ConfigureControls() override;

    void applyConfiguration();

protected:
    bool event(QEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void hideEvent(QHideEvent* e) override;

private:
    // Slots 0..11 are DS keys; then touch-at-point and turbo.
    enum { SlotTouch = kDSKeyCount, SlotTurbo, SlotCount };
    enum Column { ColKey = 0, ColPad = 1 };

    struct Row {
        QPushButton* key = nullptr;
        QPushButton* pad = nullptr;
    };

    void buildUi();
    QPushButton* makeBindButton(int slot, Column col);
    void addRow(QGridLayout* grid, int gridRow, int slot, const QString& label);

    Profile& cur() { return m_profiles[m_current]; }
    Binding& slotBinding(int slot, Column col);
    Binding slotDefault(int slot, Column col) const;
    QString slotLabel(int slot) const;
    QPushButton* slotButton(int slot, Column col) const;

    void refreshFromProfile();
    void refreshButtons();
    void refreshDevices();
    void refreshProfileCombo();
    void updateDeadzoneLabel();

    void startCapture(int slot, Column col);
    void finishCapture(const Binding& b);
    void cancelCapture();
    void endCapture();
    void assignBinding(int slot, Column col, const Binding& b);
    void showContextMenu(int slot, Column col, const QPoint& globalPos);

    void onProfileSelected(int index);
    void newProfile();
    void deleteProfile();
    void renameProfile();
    void restoreDefaults();
    void clearAll();

    InputManager* m_input = nullptr;
    QVector<Profile> m_profiles;
    int m_current = 0;
    bool m_updating = false;

    QComboBox* m_profileCombo = nullptr;
    QPushButton* m_newButton = nullptr;
    QPushButton* m_deleteButton = nullptr;
    QPushButton* m_renameButton = nullptr;
    QComboBox* m_deviceCombo = nullptr;
    QCheckBox* m_stickDpad = nullptr;
    QSlider* m_deadzoneSlider = nullptr;
    QLabel* m_deadzoneLabel = nullptr;
    QSpinBox* m_touchX = nullptr;
    QSpinBox* m_touchY = nullptr;
    QPushButton* m_turboKeyButton = nullptr;
    std::array<Row, SlotCount> m_rows{};

    // capture state
    int m_captureSlot = -1;
    Column m_captureCol = ColKey;
    QTimer* m_captureTimer = nullptr;
};

} // namespace Sunny
