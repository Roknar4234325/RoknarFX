#include "MainComponent.h"
#include "ProfileManager.h"

MainComponent::MainComponent(std::function<void()> onMinimizeToTray)
    : minimizeCallback(std::move(onMinimizeToTray))
{
    setLookAndFeel(&lookAndFeel);

    brandLabel.setText("ROKNARFX", juce::dontSendNotification);
    brandLabel.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    brandLabel.setColour(juce::Label::textColourId, MixerLookAndFeel::textMain);
    addAndMakeVisible(brandLabel);

    refreshBtn.onClick = [this]
    {
        audioEngine.refreshDeviceList();
        for (auto& s : inputStrips) s->refreshDeviceList();
        for (auto& b : busStrips) b->refreshDeviceList();
    };
    addAndMakeVisible(refreshBtn);

    profileCombo.setTextWhenNothingSelected("Profiles...");
    profileCombo.onChange = [this]
    {
        const juce::String name = profileCombo.getText();
        if (name.isNotEmpty())
            loadProfileByName(name);
    };
    addAndMakeVisible(profileCombo);

    saveProfileBtn.onClick = [this]
    {
        juce::String name = profileCombo.getText();
        if (name.isEmpty())
            name = "default";
        ProfileManager::saveProfile(audioEngine, name);
        refreshProfilesCombo(name);
    };
    addAndMakeVisible(saveProfileBtn);

    saveAsBtn.onClick = [this]
    {
        auto* aw = new juce::AlertWindow("Save Profile", "Enter a profile name:", juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor("name", "my_profile", "Profile Name:");
        aw->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
        aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

        aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw](int result)
        {
            std::unique_ptr<juce::AlertWindow> cleanup(aw);
            if (result == 1)
            {
                const juce::String name = aw->getTextEditorContents("name").trim();
                if (name.isNotEmpty())
                {
                    ProfileManager::saveProfile(audioEngine, name);
                    refreshProfilesCombo(name);
                }
            }
        }));
    };
    addAndMakeVisible(saveAsBtn);

    trayBtn.onClick = [this]
    {
        if (minimizeCallback)
            minimizeCallback();
    };
    addAndMakeVisible(trayBtn);

    for (int i = 0; i < AudioEngine::NumInputs; ++i)
    {
        inputStrips[i] = std::make_unique<InputStripComponent>(audioEngine, i);
        addAndMakeVisible(*inputStrips[i]);
    }

    for (int b = 0; b < AudioEngine::NumBuses; ++b)
    {
        busStrips[b] = std::make_unique<OutputBusComponent>(audioEngine, b);
        addAndMakeVisible(*busStrips[b]);
    }

    // Load default profile if present
    if (ProfileManager::loadProfile(audioEngine, "default"))
        syncAllStrips();

    refreshProfilesCombo("default");
    setSize(1140, 800);
    startTimerHz(30);
}

MainComponent::~MainComponent()
{
    stopTimer();
    saveDefaultProfile();
    setLookAndFeel(nullptr);
}

void MainComponent::loadProfileByName(const juce::String& name)
{
    if (ProfileManager::loadProfile(audioEngine, name))
    {
        syncAllStrips();
        refreshProfilesCombo(name);
    }
}

void MainComponent::saveDefaultProfile()
{
    ProfileManager::saveProfile(audioEngine, "default");
}

void MainComponent::refreshProfilesCombo(const juce::String& selectName)
{
    profileCombo.clear(juce::dontSendNotification);
    const auto profiles = ProfileManager::listProfiles();
    int id = 1;
    int selId = 0;
    for (const auto& p : profiles)
    {
        profileCombo.addItem(p, id);
        if (p == selectName)
            selId = id;
        ++id;
    }
    if (selId > 0)
        profileCombo.setSelectedId(selId, juce::dontSendNotification);
}

void MainComponent::syncAllStrips()
{
    for (auto& s : inputStrips) s->syncFromEngine();
    for (auto& b : busStrips) b->syncFromEngine();
}

void MainComponent::timerCallback()
{
    for (auto& s : inputStrips) s->updateMeter();
    for (auto& b : busStrips) b->updateMeter();
}

void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(MixerLookAndFeel::bgDark);

    // Top bar gradient background
    juce::ColourGradient topGrad(MixerLookAndFeel::panelBg, 0.0f, 0.0f,
                                 MixerLookAndFeel::stripBgBot, 0.0f, 48.0f, false);
    g.setGradientFill(topGrad);
    g.fillRect(0, 0, getWidth(), 48);

    // Subtle crimson accent line under header
    g.setColour(MixerLookAndFeel::accentRed.withAlpha(0.7f));
    g.fillRect(0, 47, getWidth(), 2);

    // Brand crimson indicator bar
    g.setColour(MixerLookAndFeel::accentRed);
    g.fillRoundedRectangle(10.0f, 13.0f, 4.0f, 22.0f, 2.0f);

    // Section headers
    auto area = getLocalBounds();
    area.removeFromTop(49);
    auto mixerArea = area.reduced(8, 4);
    const int totalW = mixerArea.getWidth();
    const int busAreaW = juce::jmin(420, static_cast<int>(totalW * 0.36f));
    auto busesHeader = mixerArea.removeFromRight(busAreaW).removeFromTop(18);
    mixerArea.removeFromRight(8);
    auto inputsHeader = mixerArea.removeFromTop(18);

    g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    g.setColour(MixerLookAndFeel::textDim);
    g.drawText("INPUT CHANNELS", inputsHeader.reduced(4, 0), juce::Justification::centredLeft);
    g.drawText("OUTPUT BUSES", busesHeader.reduced(4, 0), juce::Justification::centredLeft);
}

void MainComponent::resized()
{
    auto area = getLocalBounds();

    // Top bar
    auto topBar = area.removeFromTop(48).reduced(10, 9);
    topBar.removeFromLeft(8); // space for crimson indicator bar
    brandLabel.setBounds(topBar.removeFromLeft(116));
    topBar.removeFromLeft(12);
    refreshBtn.setBounds(topBar.removeFromLeft(120));
    topBar.removeFromLeft(12);

    trayBtn.setBounds(topBar.removeFromRight(100));
    topBar.removeFromRight(8);
    saveAsBtn.setBounds(topBar.removeFromRight(84));
    topBar.removeFromRight(6);
    saveProfileBtn.setBounds(topBar.removeFromRight(60));
    topBar.removeFromRight(6);
    profileCombo.setBounds(topBar.removeFromRight(160));

    // Mixer strips (leave 18px for section headers)
    area.removeFromTop(1);
    auto mixerArea = area.reduced(8, 4);
    mixerArea.removeFromTop(18);
    const int totalW = mixerArea.getWidth();
    const int busAreaW = juce::jmin(420, static_cast<int>(totalW * 0.36f));
    auto busesArea = mixerArea.removeFromRight(busAreaW);
    mixerArea.removeFromRight(8); // gap between inputs and buses

    const int inW = mixerArea.getWidth() / AudioEngine::NumInputs;
    for (int i = 0; i < AudioEngine::NumInputs; ++i)
        inputStrips[i]->setBounds(mixerArea.removeFromLeft(inW));

    const int busW = busesArea.getWidth() / AudioEngine::NumBuses;
    for (int b = 0; b < AudioEngine::NumBuses; ++b)
        busStrips[b]->setBounds(busesArea.removeFromLeft(busW));
}
