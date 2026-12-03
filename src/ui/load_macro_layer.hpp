#pragma once

#include "../includes.hpp"
#include "record_layer.hpp"
#include <atomic>
#include <iterator>
#include <locale>
#include <memory>
#include <string>
#include <ctime>

struct MacroIndexSnapshot;

struct MacroListEntry {
        std::filesystem::path path;
        std::string name;
        std::string searchName;
        std::time_t date = 0;
};

class MacroCell : public CCNode {
	std::string name;
	std::filesystem::path path;
	std::time_t date;

	geode::Popup* menuLayer = nullptr;
	geode::Popup* mergeLayer = nullptr;
	CCLayer* loadLayer = nullptr;

	bool isMerge = false;
	
public:

	CCMenu* menu = nullptr;
	CCMenuItemToggler* toggler = nullptr;
	CCMenuItemToggler* favoriteToggle = nullptr;

	static MacroCell* create(std::filesystem::path path, std::string name, std::time_t date, geode::Popup* menuLayer, geode::Popup* mergeLayer, CCLayer* loadLayer);

	bool init(std::filesystem::path path, std::string name, std::time_t date, geode::Popup* menuLayer, geode::Popup* mergeLayer, CCLayer* loadLayer);

	void onLoad(CCObject*);

	void handleLoad();

	void onDelete(CCObject*);

	void deleteMacro(bool reload);

        void onSelect(CCObject*);
        void onFavorite(CCObject*);

        void selectMacro(bool single);
        std::filesystem::path const& getPath() const {
                return path;
        }
};

class LoadMacroLayer : public xdb::Popup<geode::Popup*, geode::Popup*, bool> {
public:

	geode::Popup* menuLayer = nullptr;
	geode::Popup* mergeLayer = nullptr;
	CCMenu* menu = nullptr;

	CCMenuItemToggler* selectAllToggle = nullptr;
	CCMenuItemToggler* sortToggle = nullptr;
	CCMenuItemToggler* favoritesToggle = nullptr;

	CCMenuItemToggler* p1Toggle = nullptr;
	CCMenuItemToggler* p2Toggle = nullptr;
	CCMenuItemToggler* owToggle = nullptr;

	CCMenuItemSpriteExtra* searchOff = nullptr;
	TextInput* searchInput = nullptr;
	CCNode* loadingOverlay = nullptr;
	CCLabelBMFont* loadingLabel = nullptr;

	CCLabelBMFont* macroCountLbl = nullptr;
	geode::ScrollLayer* macroScroll = nullptr;
	geode::Scrollbar* macroScrollbar = nullptr;
	CCMenu* macroListMenu = nullptr;

	std::vector<MacroCell*> selectedMacros;
	std::vector<MacroCell*> allMacros;
	std::string search = "";

	bool isAutosaves = false;
	bool isMerge = false;
	bool invertSort = false;
	bool favoritesOnly = false;
        bool queuedRefresh = false;
        bool listLoadInProgress = false;
        float queuedScroll = 0.f;
        int listLoadGeneration = 0;

        std::shared_ptr<std::atomic_bool> listLoadCancel;
        std::mutex listLoadMutex;
        std::vector<MacroListEntry> pendingMacroEntries;
        std::shared_ptr<const MacroIndexSnapshot> macroIndexSnapshot;
        bool indexDirty = true;
        void requestSearch(float dt = 0.f);
        std::vector<MacroListEntry> loadedMacroEntries;

	static LoadMacroLayer* create(geode::Popup* layer, geode::Popup* layer2, bool autosaves);

	bool setup(geode::Popup* layer, geode::Popup* layer2, bool autosaves) override;

	static void open(geode::Popup* layer, geode::Popup* layer2, bool autosaves = false);

	void openFolder(CCObject*) {
		file::openFolder(asp::fs::Path::fromStdPath(Global::getFolderSettingPath(isAutosaves ? "autosaves_folder" : "macros_folder")));
	}

	void textChanged(TextInput* p);

	void clearSearch(CCObject*);

        void addList(bool refresh = false, float prevScroll = 0.f);
        void populateList(bool refresh = false, float prevScroll = 0.f);
        void performQueuedListLoad();
        void startBackgroundListLoad(bool refresh = false, float prevScroll = 0.f);
        void drainPendingListEntries();
        void finishBackgroundListLoad();
        void cancelBackgroundListLoad();
        void clearListNodes();
        void rebuildListFromLoaded(bool refresh = false, float prevScroll = 0.f);
        void appendLoadedListEntries();
        void updateDynamicListLayout(float prevScroll = 0.f, bool restoreScroll = false);
        void updateListCulling(float dt = 0.f);
        void showLoadingScreen();
        void hideLoadingScreen();
        void onExit() override;

	void reloadList(int amount = 1);

	void deleteSelected(CCObject*);

	void onSelectAll(CCObject*);

	void onImportMacro(CCObject*);

	void updateSort(CCObject*);
	void updateFavoritesFilter(CCObject*);

	bool isFavorite(std::filesystem::path const& path) const;
	void setFavorite(std::filesystem::path const& path, bool favorite);
};
