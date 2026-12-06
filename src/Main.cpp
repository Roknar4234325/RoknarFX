#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "MainComponent.h"
#include "ProfileManager.h"
#include "BinaryData.h"

class RoknarFXTrayIcon : public juce::SystemTrayIconComponent
{
public:
    RoknarFXTrayIcon(std::function<void()> onToggleWindow,
                     std::function<void(const juce::String&)> onLoadProfile,
                     std::function<void()> onQuit)
        : toggleWindow(std::move(onToggleWindow)),
          loadProfile(std::move(onLoadProfile)),
          quitApp(std::move(onQuit))
    {
        setIconImage(createTrayIconImage(), createTrayIconImage());
        setIconTooltip("RoknarFX Virtual Audio Mixer");
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isRightButtonDown())
        {
            juce::PopupMenu menu;
            menu.addItem(1, "Show / Hide RoknarFX");
            menu.addSeparator();

            juce::PopupMenu profileMenu;
            const auto profiles = ProfileManager::listProfiles();
            int id = 100;
            for (const auto& p : profiles)
                profileMenu.addItem(id++, p);
            menu.addSubMenu("Load Profile", profileMenu);

            menu.addSeparator();
            menu.addItem(2, "Quit");

            menu.showMenuAsync(juce::PopupMenu::Options(), [this, profiles](int res)
            {
                if (res == 1 && toggleWindow)
                    toggleWindow();
                else if (res == 2 && quitApp)
                    quitApp();
                else if (res >= 100 && res - 100 < profiles.size() && loadProfile)
                    loadProfile(profiles[res - 100]);
            });
        }
        else
        {
            if (toggleWindow)
                toggleWindow();
        }
    }

private:
    static juce::Image createTrayIconImage()
    {
        auto img = juce::ImageFileFormat::loadFrom(BinaryData::roknarfx_icon_png,
                                                   BinaryData::roknarfx_icon_pngSize);
        if (img.isValid())
            return img.rescaled(32, 32, juce::Graphics::highResamplingQuality);

        juce::Image fallback(juce::Image::ARGB, 32, 32, true);
        juce::Graphics g(fallback);
        g.setColour(MixerLookAndFeel::bgDark);
        g.fillRoundedRectangle(2.0f, 2.0f, 28.0f, 28.0f, 6.0f);
        g.setColour(MixerLookAndFeel::accentRed);
        g.fillRoundedRectangle(7.0f, 10.0f, 4.0f, 14.0f, 1.5f);
        g.fillRoundedRectangle(14.0f, 6.0f, 4.0f, 18.0f, 1.5f);
        g.fillRoundedRectangle(21.0f, 12.0f, 4.0f, 12.0f, 1.5f);
        return fallback;
    }

    std::function<void()> toggleWindow;
    std::function<void(const juce::String&)> loadProfile;
    std::function<void()> quitApp;
};

class RoknarFXApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override       { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override    { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override             { return false; }

    void initialise(const juce::String&) override
    {
        mainWindow = std::make_unique<MainWindow>(getApplicationName(), [this]
        {
            if (mainWindow != nullptr)
                mainWindow->setVisible(false);
        });

        trayIcon = std::make_unique<RoknarFXTrayIcon>(
            [this]
            {
                if (mainWindow == nullptr) return;
                const bool show = !mainWindow->isVisible();
                mainWindow->setVisible(show);
                if (show)
                    mainWindow->toFront(true);
            },
            [this](const juce::String& profileName)
            {
                if (mainWindow != nullptr)
                    if (auto* mc = dynamic_cast<MainComponent*>(mainWindow->getContentComponent()))
                        mc->loadProfileByName(profileName);
            },
            [] { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
        );
    }

    void shutdown() override
    {
        trayIcon.reset();
        mainWindow.reset();
    }

    void systemRequestedQuit() override
    {
        quit();
    }

    class MainWindow : public juce::DocumentWindow
    {
    public:
        MainWindow(const juce::String& name, std::function<void()> onMinimizeToTray)
            : DocumentWindow(name, MixerLookAndFeel::bgDark, DocumentWindow::allButtons),
              minimizeCallback(std::move(onMinimizeToTray))
        {
            setUsingNativeTitleBar(true);
            auto appIcon = juce::ImageFileFormat::loadFrom(BinaryData::roknarfx_icon_png,
                                                           BinaryData::roknarfx_icon_pngSize);
            if (appIcon.isValid())
                setIcon(appIcon);
            setContentOwned(new MainComponent(minimizeCallback), true);
            setResizable(true, true);
            setResizeLimits(960, 580, 1920, 1200);
            centreWithSize(getWidth(), getHeight());
            setVisible(true);
        }

        void closeButtonPressed() override
        {
            if (minimizeCallback)
                minimizeCallback();
        }

    private:
        std::function<void()> minimizeCallback;
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainWindow)
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<RoknarFXTrayIcon> trayIcon;
};

START_JUCE_APPLICATION(RoknarFXApplication)
