#include "PluginEditor.h"
#include "PluginProcessor.h"

CPMEAudioProcessorEditor::CPMEAudioProcessorEditor(CPMEAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor_(p)
{
    setSize (600, 400);
    
    // Title
    titleLabel_.setText("CPME Sampler - Curve-Programmable Multi-Layer Engine", juce::dontSendNotification);
    titleLabel_.setFont(juce::Font(16.f, juce::Font::bold));
    addAndMakeVisible(titleLabel_);
    
    // Load sample button (worker thread async load)
    loadSampleButton_.setButtonText("Load Sample");
    loadSampleButton_.onClick = [this]() {
        juce::FileChooser chooser("Select a sample file...",
                                   juce::File::getSpecialLocation(juce::File::userMusicDirectory),
                                   "*.wav;*.aiff;*.mp3;*.flac");
        if (chooser.browseForFileToOpen()) {
            // Async load on worker thread
            juce::Thread::launch([this, file = chooser.getResult()]() {
                audioProcessor_.getEngine().loadSampleFile(file);
            });
        }
    };
    addAndMakeVisible(loadSampleButton_);
    
    // Transport controls
    stopButton_.setButtonText("Stop (Space)");
    stopButton_.onClick = [this]() {
        audioProcessor_.triggerStop();
    };
    addAndMakeVisible(stopButton_);
    
    playButton_.setButtonText("Play");
    playButton_.onClick = [this]() {
        audioProcessor_.triggerPlay();
    };
    addAndMakeVisible(playButton_);
}

CPMEAudioProcessorEditor::~CPMEAudioProcessorEditor()
{
}

void CPMEAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::darkgrey);
    
    g.setColour(juce::Colours::white);
    g.setFont(14.0f);
    
    // Display current snapshot info
    const auto& snapshot = audioProcessor_.getEngine().getCurrentSnapshot();
    g.drawText("Snapshot Version: " + juce::String(snapshot.version.load()),
               20, 80, getWidth() - 40, 20, juce::Justification::left);
    
    g.drawText("Valid: " + juce::String(snapshot.valid.load() ? "Yes" : "No"),
               20, 105, getWidth() - 40, 20, juce::Justification::left);
    
    // Instructions
    g.setColour(juce::Colours::lightgrey);
    g.drawText("Use MIDI keyboard or QWERTY to play notes.\n"
               "Press Space for stop with exponential release.\n"
               "Curves are composed UI-side, sampled audio-side.",
               20, 150, getWidth() - 40, 60, juce::Justification::centredTop);
}

void CPMEAudioProcessorEditor::resized()
{
    juce::FlexBox fb;
    fb.flexDirection = juce::FlexBox::Direction::column;
    fb.justifyContent = juce::FlexBox::JustifyContent::flexStart;
    
    const float margin = 20.f;
    const float btnHeight = 40.f;
    
    // Title at top
    titleLabel_.setBounds(margin, margin, getWidth() - 2*margin, 30.f);
    
    // Buttons row
    fb.items.add(juce::FlexItem(loadSampleButton_).withWidth(150.f).withHeight(btnHeight));
    fb.items.add(juce::FlexItem(stopButton_).withWidth(120.f).withHeight(btnHeight));
    fb.items.add(juce::FlexItem(playButton_).withWidth(120.f).withHeight(btnHeight));
    
    fb.performLayout(getLocalBounds().toFloat().withTop(70.f).withHeight(btnHeight + 20.f));
    
    loadSampleButton_.setBounds(margin, 70.f, 150.f, btnHeight);
    stopButton_.setBounds(margin + 160.f, 70.f, 120.f, btnHeight);
    playButton_.setBounds(margin + 290.f, 70.f, 120.f, btnHeight);
}

bool CPMEAudioProcessorEditor::keyPressed(const juce::KeyPress& key)
{
    // Spacebar triggers stop with exponential release (~5ms)
    if (key.getKeyCode() == juce::KeyPress::spaceKey) {
        audioProcessor_.triggerStop();
        return true;
    }
    
    return false;
}
