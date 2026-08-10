#include <juce_audio_devices/juce_audio_devices.h>
#include "MainComponent.h"
#include "UI/EmberLookAndFeel.h"

class EmberApplication : public juce::JUCEApplication
{
public:
    EmberApplication() {}

    const juce::String getApplicationName() override { return "Ember"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise(const juce::String& /*commandLine*/) override
    {
        mainWindow.reset(new MainWindow(getApplicationName()));
    }

    void shutdown() override
    {
        mainWindow = nullptr;
    }

    void systemRequestedQuit() override
    {
        quit();
    }

    void anotherInstanceStarted(const juce::String& /*commandLine*/) override {}

    class MainWindow : public juce::DocumentWindow
    {
    public:
        MainWindow(juce::String name)
            : DocumentWindow(name, EmberColours::soot, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar(false);
            setTitleBarHeight(0);
            setResizable(true, false);
            setResizeLimits(900, 600, 32768, 32768);

           #if JUCE_MAC
            resizableBorder.reset(new juce::ResizableBorderComponent(this, getConstrainer()));
            juce::Component::addChildComponent(resizableBorder.get());
           #endif

            setContentOwned(new MainComponent(this), true);
            centreWithSize(1200, 800);
            setVisible(true);
        }

        void closeButtonPressed() override
        {
            JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainWindow)
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
};

juce::JUCEApplicationBase* createNewApplication()
{
    return new EmberApplication();
}

START_JUCE_APPLICATION(EmberApplication)
