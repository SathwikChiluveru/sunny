#pragma once
// Azahar-style configuration dialog: category list on the left, pages on the
// right, OK / Cancel / Apply at the bottom.
#include <QDialog>

class QListWidget;
class QStackedWidget;

namespace Sunny {

class InputManager;
class ConfigureGeneral;
class ConfigureControls;
class ConfigureHotkeys;
class ConfigureGraphics;
class ConfigureAudio;

class ConfigureDialog : public QDialog {
    Q_OBJECT
public:
    explicit ConfigureDialog(InputManager* input, QWidget* parent = nullptr);
    ~ConfigureDialog() override;

    // Writes every tab to Settings and syncs. Emits configurationApplied().
    void applyConfiguration();

    // Resets emulation/graphics/audio/hotkey settings to defaults (keeps game
    // folders, recent files, input profiles and play time).
    static void resetSettingsToDefaults();

signals:
    // Settings changed (Apply, OK, or Reset All): reload emulator, layout, input, shortcuts.
    void configurationApplied();

private:
    void addPage(const QString& name, QWidget* page);

    QListWidget* m_list;
    QStackedWidget* m_stack;
    ConfigureGeneral* m_general;
    ConfigureControls* m_controls;
    ConfigureHotkeys* m_hotkeys;
    ConfigureGraphics* m_graphics;
    ConfigureAudio* m_audio;
};

} // namespace Sunny
