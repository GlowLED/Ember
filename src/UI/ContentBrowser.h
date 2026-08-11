#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Engine/EditHolder.h"

class ContentBrowser : public juce::Component,
                       private juce::ListBoxModel,
                       private juce::TextEditor::Listener
{
public:
    explicit ContentBrowser(EditHolder&);
    ~ContentBrowser() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    struct Item
    {
        juce::String name;
        juce::String group;
        juce::String pluginType;
        juce::String presetID;
        bool favorite = false;
    };

    EditHolder& editHolder;
    juce::Label titleLabel;
    enum class Tab { samples, instruments, effects, files, favorites };
    Tab activeTab = Tab::samples;
    juce::TextEditor searchEditor;
    juce::ListBox listBox;
    juce::TextButton samplesTab { "Samples" };
    juce::TextButton instrumentsTab { "Instruments" };
    juce::TextButton effectsTab { "Effects" };
    juce::TextButton filesTab { "Files" };
    juce::TextButton favoritesTab { "Favorites" };
    juce::TextButton previewButton { "Preview" };
    juce::TextButton addTrackButton { "+ Track" };
    juce::TextButton importButton { "Import audio" };
    juce::TextButton addFolderButton { "+ User sample folder" };
    std::vector<Item> allItems;
    std::vector<int> filteredItems;
    std::unique_ptr<juce::PropertiesFile> settings;
    juce::String lastUsedKey;
    juce::AudioFormatManager previewFormats;
    juce::AudioTransportSource previewTransport;
    juce::AudioSourcePlayer previewPlayer;
    std::unique_ptr<juce::AudioFormatReaderSource> previewSource;

    int getNumRows() override;
    void paintListBoxItem(int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;
    void textEditorTextChanged(juce::TextEditor&) override;
    void rebuildFilter();
    void ensureTrackSelected();
    void scanUserDirectory(const juce::File&);
    juce::String getItemKey(const Item&) const;
    void markLastUsed(Item&);
    void showTab(Tab);
    bool itemMatchesTab(const Item&) const;
    void previewSelectedItem();
};
