#include "load_macro_layer.hpp"
#include "../pathfinding/format.hpp"
#include "scroll_ui.hpp"
#include "macro_search_index.hpp"
#include "macro_index_service.hpp"
#include <condition_variable>
#include <map>
#include <chrono>
#include "macro_editor.hpp"

#include <Geode/modify/CCMenu.hpp>
#include <sstream>
#include <unordered_set>
#ifdef GEODE_IS_WINDOWS
#include <Windows.h>
#endif

struct MacroIndexSnapshot {
    std::filesystem::path folder;
    std::vector<MacroListEntry> entries;
    geobot::MacroSearchIndex index;
};

namespace {
#ifdef GEODE_IS_WINDOWS
	// Keep C++ temporaries in a separate frame from the SEH guard.
	void importMacroInto(Macro& output, std::vector<std::uint8_t> const& data) {
		output = Macro::importData(data);
	}

	bool importMacroWithSEH(Macro& output, std::vector<std::uint8_t> const& data) {
		__try {
			importMacroInto(output, data);
			return true;
		}
		// Let C++ exceptions reach the caller's catch block and unwind normally.
		__except (GetExceptionCode() == 0xE06D7363u
			? EXCEPTION_CONTINUE_SEARCH : EXCEPTION_EXECUTE_HANDLER) {
			return false;
		}
	}
#endif

	// A row's touch handler may swallow the tap before TextInput sees it.
	// Release IME focus explicitly while the search field is still alive.
	void dismissMacroSearchKeyboard(LoadMacroLayer* layer) {
#if defined(GEODE_IS_ANDROID) || defined(GEODE_IS_IOS)
		if (layer->searchInput)
			layer->searchInput->unfocus();
#else
		(void)layer;
#endif
	}

	CCSprite* createFavoriteSprite(bool active);

	constexpr size_t kMacroListBatchSize = 12;
	constexpr float kMacroRowHeight = 35.f;
	constexpr float kMacroListWidth = 323.f;
	constexpr float kMacroListHeight = 180.f;
	constexpr float kMacroListOffsetX = 0.f;
	constexpr float kMacroListOffsetY = -20.f;
	constexpr char const* FAVORITE_MACROS_KEY = "favorite_macros";

	bool isMacroFile(std::filesystem::path const& path) {
		auto ext = path.extension();
		return ext == ".gdr" || ext == ".xd" || ext == ".json" || ext == ".gbpath";
	}

	std::string macroDisplayName(std::filesystem::path const& path) {
		std::string filename = path.filename().string();
		std::string name = filename.substr(0, filename.find_last_of('.'));
		if (path.extension() == ".json" && path.stem().extension() == ".gdr")
			name = name.substr(0, name.find_last_of('.'));
		return name;
	}

	std::string macroPathID(std::filesystem::path const& path) {
		return path.lexically_normal().generic_string();
	}

	std::unordered_set<std::string> parseFavoriteIDs(std::string const& favoritesRaw) {
		std::unordered_set<std::string> favorites;
		std::istringstream favoriteStream(favoritesRaw);
		std::string favorite;
		while (std::getline(favoriteStream, favorite)) {
			if (!favorite.empty())
				favorites.insert(favorite);
		}
		return favorites;
	}

	std::vector<MacroListEntry> buildMacroIndex(std::filesystem::path const& folder, std::atomic_bool const& cancel) {
		std::vector<MacroListEntry> entries;
		std::error_code ec;
		std::filesystem::directory_iterator it(folder, ec);
		std::filesystem::directory_iterator end;
		while (!ec && it != end && !cancel.load()) {
			auto const& dirEntry = *it;
			if (!dirEntry.is_regular_file(ec)) {
				ec.clear();
				it.increment(ec);
				continue;
			}

			std::filesystem::path macroPath = dirEntry.path();
			if (isMacroFile(macroPath)) {
				MacroListEntry info;
				info.path = macroPath;
				info.name = macroDisplayName(macroPath);
				info.searchName = Utils::toLower(info.name);
#ifdef GEODE_IS_WINDOWS
				info.date = Utils::getFileCreationTime(macroPath);
#endif
				entries.push_back(std::move(info));
			}

			it.increment(ec);
		}

		return entries;
	}
}


namespace {
struct IndexSlot {
    std::mutex mutex;
    std::condition_variable ready;
    std::shared_ptr<const MacroIndexSnapshot> snapshot;
    std::atomic_uint64_t revision{1};
    uint64_t builtRevision = 0;
    bool building = false;
    std::filesystem::file_time_type stamp{};
};
std::shared_ptr<IndexSlot> indexSlot(std::filesystem::path const& folder) {
    static std::mutex mutex;
    static std::map<std::filesystem::path, std::shared_ptr<IndexSlot>> slots;
    std::lock_guard lock(mutex);
    auto& slot = slots[folder.lexically_normal()];
    if (!slot) slot = std::make_shared<IndexSlot>();
    return slot;
}
std::shared_ptr<const MacroIndexSnapshot> sharedMacroIndex(std::filesystem::path const& folder) {
    auto slot = indexSlot(folder);
    std::unique_lock lock(slot->mutex);
    for (;;) {
        std::error_code ec;
        auto stamp = std::filesystem::last_write_time(folder, ec);
        auto revision = slot->revision.load();
        if (slot->snapshot && !ec && slot->stamp == stamp && slot->builtRevision == revision)
            return slot->snapshot;
        if (slot->building) {
            slot->ready.wait(lock, [&]{ return !slot->building; });
            continue;
        }
        slot->building = true;
        lock.unlock();
        std::shared_ptr<MacroIndexSnapshot> fresh;
        try {
            fresh = std::make_shared<MacroIndexSnapshot>();
            fresh->folder = folder;
            std::atomic_bool neverCancel{false};
            fresh->entries = buildMacroIndex(folder, neverCancel);
            for (auto const& entry : fresh->entries) fresh->index.add(entry.searchName);
        } catch (...) {
            lock.lock();
            slot->building = false;
            slot->ready.notify_all();
            throw;
        }
        lock.lock();
        slot->snapshot = fresh;
        slot->stamp = stamp;
        slot->builtRevision = revision;
        slot->building = false;
        slot->ready.notify_all();
        if (slot->revision.load() == revision) return fresh;
    }
}
}
void geobot::macroindex::warm(std::filesystem::path folder) {
    if (folder.empty()) return;
    std::thread([folder = std::move(folder)] {
        try { sharedMacroIndex(folder); } catch (...) {}
    }).detach();
}
void geobot::macroindex::invalidate(std::filesystem::path folder) {
    if (folder.empty()) return;
    indexSlot(folder)->revision.fetch_add(1);
    warm(std::move(folder));
}

class $modify(CCMenu) {
	virtual bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) {
		CCScene* scene = CCDirector::sharedDirector()->getRunningScene();
		if (!scene) return CCMenu::ccTouchBegan(touch, event);
		LoadMacroLayer* layer = scene->getChildByType<LoadMacroLayer>(0);

        if (!layer) return CCMenu::ccTouchBegan(touch, event);

        cocos2d::CCPoint pos = touch->getLocation();
		if (!layer->macroScroll) return CCMenu::ccTouchBegan(touch, event);
		auto local = layer->macroScroll->convertToNodeSpace(pos);
		auto size = layer->macroScroll->getContentSize();
		if (CCRect{0.f, 0.f, size.width, size.height}.containsPoint(local)) return CCMenu::ccTouchBegan(touch, event);

		for (MacroCell* cell : layer->allMacros) {
			if (cell->menu == this)
			 	return false;
		}

		return CCMenu::ccTouchBegan(touch, event);
	}
};

void LoadMacroLayer::open(geode::Popup* layer, geode::Popup* layer2, bool autosaves) {
	std::filesystem::path path = Global::getFolderSettingPath(autosaves ? "autosaves_folder" : "macros_folder");
	std::error_code ec;
	if (!std::filesystem::is_directory(path, ec))
		return FLAlertLayer::create("Error", "The selected macro folder is unavailable.", "Ok")->show();

	LoadMacroLayer* layerReal = create(layer, layer2, autosaves);
	if (!layerReal) return;
	layerReal->m_noElasticity = true;
	layerReal->show();
}

void LoadMacroLayer::textChanged(TextInput* node) {
	search = Utils::toLower(node->getString());
	if (search != "") {
		searchOff->setVisible(true);
		searchOff->setOpacity(184);
	}
	else
		searchOff->setVisible(false);

	unschedule(schedule_selector(LoadMacroLayer::requestSearch));
	scheduleOnce(schedule_selector(LoadMacroLayer::requestSearch), 0.12f);
}

void LoadMacroLayer::requestSearch(float) {
	reloadList(0);
}

void LoadMacroLayer::reloadList(int amount) {
	unschedule(schedule_selector(LoadMacroLayer::requestSearch));
	if (amount != 0) geobot::macroindex::invalidate(Global::getFolderSettingPath(isAutosaves ? "autosaves_folder" : "macros_folder"));
	CCNode* listLayer = menu->getChildByID("list-layer");
	if (!listLayer) {
		addList();
		return;
	}

	int childrenCount = 0;
	float posY = 0.f;
	if (macroScroll && macroScroll->m_contentLayer) {
		childrenCount = static_cast<int>(allMacros.size());
		posY = geobot::scrollui::offsetFromTop(macroScroll->m_contentLayer->getPositionY(), macroScroll->getContentSize().height, macroScroll->m_contentLayer->getContentSize().height);
	}

	clearListNodes();

	selectedMacros.clear();
	allMacros.clear();

	if (!isMerge)
		selectAllToggle->toggle(false);

	addList(childrenCount > 0 && amount != 0, posY);
}

void LoadMacroLayer::showLoadingScreen() {
	if (!loadingOverlay) {
		CCSize layerSize = m_mainLayer->getContentSize();

		CCNode* dim = CCNode::create();
		dim->setContentSize(layerSize);
		dim->setAnchorPoint({ 0.f, 0.f });
		dim->setPosition({ 0, 0 });

		loadingLabel = CCLabelBMFont::create(isAutosaves ? "Loading Autosaves..." : "Loading Macros...", "bigFont.fnt");
		loadingLabel->setScale(0.32f);
		loadingLabel->setOpacity(150);
		loadingLabel->setAnchorPoint({ 1.f, 0.5f });
		loadingLabel->setPosition({ layerSize.width - 18.f, 33.f });
		dim->addChild(loadingLabel);

		loadingOverlay = dim;
		loadingOverlay->setID("loading-overlay");
		m_mainLayer->addChild(loadingOverlay, 300);
	}

	if (loadingLabel)
		loadingLabel->setString((isAutosaves ? "Loading Autosaves..." : "Loading Macros..."));

	if (loadingOverlay)
		loadingOverlay->setVisible(true);
}

void LoadMacroLayer::hideLoadingScreen() {
	if (loadingOverlay)
		loadingOverlay->setVisible(false);
}

void LoadMacroLayer::deleteSelected(CCObject*) {
	int amount = selectedMacros.size();
	if (amount < 1) return;

	geode::createQuickPopup(
		"Warning",
		"Are you sure you want to <cr>delete</c> <cy>" + std::to_string(amount) + "</c> " + (isAutosaves ? "autosave" : "macro") + "(s)?",
		"Cancel", "Yes",
		[this, amount](auto, bool btn2) {
			if (btn2) {
				for (size_t i = 0; i < this->selectedMacros.size(); i++)
					this->selectedMacros[i]->deleteMacro(false);

				this->reloadList(amount);
				Notification::create("Macros Deleted", NotificationIcon::Success)->show();
			}
		}
	);

}

void LoadMacroLayer::onSelectAll(CCObject* obj) {
	dismissMacroSearchKeyboard(this);
	bool on = !static_cast<CCMenuItemToggler*>(obj)->isToggled();

	for (size_t i = 0; i < allMacros.size(); i++) {
		CCMenuItemToggler* toggle = allMacros[i]->toggler;
		if (toggle->isToggled() == on) continue;

		toggle->toggle(on);
		allMacros[i]->selectMacro(false);
	}
}

LoadMacroLayer* LoadMacroLayer::create(geode::Popup* layer, geode::Popup* layer2, bool autosaves) {
	LoadMacroLayer* ret = new LoadMacroLayer();
	if (ret->initAnchored(385, 291, layer, layer2, autosaves)) {
		ret->autorelease();
		return ret;
	}

	delete ret;
	return nullptr;
}

void LoadMacroLayer::onImportMacro(CCObject*) {
	FLAlertLayer::create(
		"Notice",
		"Import via file picker is temporarily disabled on this Geode v5 migration branch.",
		"Ok"
	)->show();
}

bool LoadMacroLayer::setup(geode::Popup* layer, geode::Popup* layer2, bool autosaves) {

	#ifdef GEODE_IS_ANDROID
	invertSort = true;
	#endif

	menu = CCMenu::create();
	menu->setPosition(m_mainLayer->getContentSize() / 2.f);
	menu->setZOrder(110);
	m_mainLayer->addChild(menu);

	Utils::setBackgroundColor(m_bgSprite);

	menuLayer = layer;
	mergeLayer = layer2;
	isAutosaves = autosaves;
	isMerge = mergeLayer != nullptr;

	setTitle(isMerge ? "Merge Macro" : "Load Macro");
	m_title->setPositionY(m_title->getPositionY() + 5);
	m_closeBtn->getDisplayNode()->setScale(0.6f);
	//adjustForLoadingScreen(); //fixes bugs

	if (!isMerge) {
		CCSprite* icon = CCSprite::createWithSpriteFrameName("GJ_plusBtn_001.png");
		icon->setScale(0.585f);
		CCMenuItemSpriteExtra* btn = CCMenuItemSpriteExtra::create(
			icon,
			this,
			menu_selector(LoadMacroLayer::onImportMacro)
		);
		btn->setPosition(ccp(165, -121));

		menu->addChild(btn);

		searchInput = TextInput::create(235, "Search Macro", "bigFont.fnt");
		searchInput->setPositionY(100);
		searchInput->setCallback([this](std::string const&) { textChanged(searchInput); });
		menu->addChild(searchInput);

		CCSprite* emptyBtn = CCSprite::createWithSpriteFrameName("GJ_plainBtn_001.png");
		emptyBtn->setScale(0.585f);
		CCSprite* folderIcon = CCSprite::createWithSpriteFrameName("folderIcon_001.png");
		folderIcon->setPosition(emptyBtn->getContentSize() / 2);
		folderIcon->setScale(0.7f);
		emptyBtn->addChild(folderIcon);
		btn = CCMenuItemSpriteExtra::create(
			emptyBtn,
			this,
			menu_selector(LoadMacroLayer::openFolder)
		);
		btn->setPosition(ccp(115, -121));

		menu->addChild(btn);

		CCSprite* spr = CCSprite::createWithSpriteFrameName("GJ_trashBtn_001.png");
		spr->setScale(0.585f);
		btn = CCMenuItemSpriteExtra::create(
			spr,
			this,
			menu_selector(LoadMacroLayer::deleteSelected)
		);
		btn->setPosition(ccp(65, -121));

		menu->addChild(btn);


	}

	CCSprite* spr1 = CCSprite::create("GJ_button_01.png");
	CCSprite* spr2 = CCSprite::createWithSpriteFrameName("GJ_sortIcon_001.png");
	spr2->setPosition({20, 20});
	spr1->addChild(spr2);

	CCSprite* spr3 = CCSprite::create("GJ_button_02.png");
	CCSprite* spr4 = CCSprite::createWithSpriteFrameName("GJ_sortIcon_001.png");
	spr4->setPosition({20, 20});
	spr3->addChild(spr4);

	sortToggle = CCMenuItemToggler::create(spr1, spr3, this, menu_selector(LoadMacroLayer::updateSort));
	sortToggle->setPosition({-145, 100});
	sortToggle->setScale(0.55f);
	sortToggle->toggle(false);
	menu->addChild(sortToggle);

	CCSprite* favoriteOff = createFavoriteSprite(false);
	CCSprite* favoriteOn = createFavoriteSprite(true);
	favoritesToggle = CCMenuItemToggler::create(
		favoriteOff,
		favoriteOn,
		this,
		menu_selector(LoadMacroLayer::updateFavoritesFilter)
	);
	favoritesToggle->setPosition({ -172, 70 });
	favoritesToggle->setScale(0.48f);
	favoritesToggle->setID("favorites-filter-toggle");
	menu->addChild(favoritesToggle);

	CCLabelBMFont* favoritesLabel = CCLabelBMFont::create("Favorites", "bigFont.fnt");
	favoritesLabel->setAnchorPoint({ 0.f, 0.5f });
	favoritesLabel->setPosition({ -157.f, 70.f });
	favoritesLabel->setScale(0.32f);
	favoritesLabel->setID("favorites-filter-label");
	menu->addChild(favoritesLabel);

	CCSprite* spriteOn = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
	CCSprite* spriteOff = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");

	selectAllToggle = CCMenuItemToggler::create(spriteOff, spriteOn, this, menu_selector(LoadMacroLayer::onSelectAll));
	selectAllToggle->setScale(0.585f);
	selectAllToggle->setPosition({ -165, -121 });

	if (!isMerge)
		menu->addChild(selectAllToggle);

	CCLabelBMFont* lbl = CCLabelBMFont::create("Select all", "bigFont.fnt");
	lbl->setScale(0.4f);
	lbl->setPosition({ -110, -121 });

	if (!isMerge)
		menu->addChild(lbl);

	CCSprite* spr = CCSprite::createWithSpriteFrameName("gj_findBtnOff_001.png");
	spr->setScale(0.685f);
	searchOff = CCMenuItemSpriteExtra::create(
		spr,
		this,
		menu_selector(LoadMacroLayer::clearSearch)
	);
	searchOff->setPosition(ccp(137, 100));
	searchOff->setVisible(false);
	menu->addChild(searchOff);

	macroCountLbl = CCLabelBMFont::create("13 Macros", "chatFont.fnt");
	macroCountLbl->setOpacity(108);
	macroCountLbl->setScale(0.55f);
	macroCountLbl->setAnchorPoint({1.f, 0.5f});
	macroCountLbl->setPosition({180, 130});
	menu->addChild(macroCountLbl);

	if (isMerge) {
		p1Toggle = CCMenuItemToggler::create(spriteOff, spriteOn, this, nullptr);
		p1Toggle->setID("p1-toggle");
		p1Toggle->setScale(0.675f);
		p1Toggle->setPosition({ -23, -121 });
		menu->addChild(p1Toggle);

		p2Toggle = CCMenuItemToggler::create(spriteOff, spriteOn, this, nullptr);
		p2Toggle->setID("p2-toggle");
		p2Toggle->setScale(0.675f);
		p2Toggle->setPosition({ 98, -121 });
		menu->addChild(p2Toggle);

		owToggle = CCMenuItemToggler::create(spriteOff, spriteOn, this, nullptr);
		owToggle->setID("ow-toggle");
		owToggle->setScale(0.675f);
		owToggle->setPosition({ -166, -121 });
		owToggle->toggle(true);
		menu->addChild(owToggle);

		lbl = CCLabelBMFont::create("Overwrite", "bigFont.fnt");
		lbl->setPosition({ -111, -121 });
		lbl->setScale(0.44f);
		menu->addChild(lbl);

		lbl = CCLabelBMFont::create("P1 only", "bigFont.fnt");
		lbl->setPosition({ 21, -121 });
		lbl->setScale(0.44f);
		menu->addChild(lbl);

		lbl = CCLabelBMFont::create("P2 only", "bigFont.fnt");
		lbl->setPosition({ 144, -121 });
		lbl->setScale(0.44f);
		menu->addChild(lbl);
	}

	addList();
	
	return true;
}

void LoadMacroLayer::clearSearch(CCObject*) {
	searchOff->setVisible(false);
	searchInput->setString("");
	search = "";

	reloadList(0);
}

void LoadMacroLayer::updateSort(CCObject*) {
	if (!sortToggle) return;

	invertSort = !sortToggle->isToggled();

	#ifdef GEODE_IS_ANDROID
	invertSort = !invertSort;
	#endif

	reloadList(0);
}

namespace {
	CCSprite* createFavoriteSprite(bool active) {
		CCSprite* sprite = CCSprite::createWithSpriteFrameName("GJ_starsIcon_001.png");
		sprite->setColor(active ? ccc3(255, 220, 70) : ccc3(120, 120, 120));
		sprite->setOpacity(active ? 255 : 170);
		return sprite;
	}
}

bool LoadMacroLayer::isFavorite(std::filesystem::path const& path) const {
	std::istringstream favorites(Mod::get()->getSavedValue<std::string>(FAVORITE_MACROS_KEY));
	std::string favorite;
	std::string id = macroPathID(path);
	while (std::getline(favorites, favorite)) {
		if (favorite == id)
			return true;
	}
	return false;
}

void LoadMacroLayer::setFavorite(std::filesystem::path const& path, bool favorite) {
	std::istringstream saved(Mod::get()->getSavedValue<std::string>(FAVORITE_MACROS_KEY));
	std::vector<std::string> favorites;
	std::string entry;
	std::string id = macroPathID(path);
	while (std::getline(saved, entry)) {
		if (!entry.empty() && entry != id)
			favorites.push_back(entry);
	}
	if (favorite)
		favorites.push_back(id);

	std::string serialized;
	for (auto const& value : favorites)
		serialized += value + "\n";
	Mod::get()->setSavedValue(FAVORITE_MACROS_KEY, serialized);
}

void LoadMacroLayer::updateFavoritesFilter(CCObject*) {
	favoritesOnly = !favoritesToggle->isToggled();
	reloadList(0);
}

void LoadMacroLayer::addList(bool refresh, float prevScroll) {
	startBackgroundListLoad(refresh, prevScroll);
}

void LoadMacroLayer::performQueuedListLoad() {
	drainPendingListEntries();
}

void LoadMacroLayer::populateList(bool refresh, float prevScroll) {
	rebuildListFromLoaded(refresh, prevScroll);
}

void LoadMacroLayer::cancelBackgroundListLoad() {
	if (listLoadCancel)
		listLoadCancel->store(true);
	listLoadCancel.reset();
	listLoadInProgress = false;

	std::lock_guard<std::mutex> lock(listLoadMutex);
	pendingMacroEntries.clear();
}

void LoadMacroLayer::clearListNodes() {
	if (CCNode* scrollbar = menu->getChildByID("scrollbar"))
		scrollbar->removeFromParentAndCleanup(true);

	if (CCNode* lbl = menu->getChildByID("no-macros-label"))
		lbl->removeFromParentAndCleanup(true);

	if (CCNode* listLayer = menu->getChildByID("list-layer"))
		listLayer->removeFromParentAndCleanup(true);

	if (CCNode* bg = menu->getChildByID("background"))
		bg->removeFromParentAndCleanup(true);
	unschedule(schedule_selector(LoadMacroLayer::updateListCulling));

	macroScroll = nullptr;
	macroScrollbar = nullptr;
	macroListMenu = nullptr;
}

void LoadMacroLayer::startBackgroundListLoad(bool refresh, float prevScroll) {
	cancelBackgroundListLoad();
	clearListNodes();

	queuedRefresh = refresh;
	queuedScroll = prevScroll;
	loadedMacroEntries.clear();
	selectedMacros.clear();
	allMacros.clear();
	if (!isMerge && selectAllToggle)
		selectAllToggle->toggle(false);

	listLoadInProgress = true;
	showLoadingScreen();
	rebuildListFromLoaded(false, 0.f);

	auto cancel = std::make_shared<std::atomic_bool>(false);
	listLoadCancel = cancel;
	int generation = ++listLoadGeneration;

	std::filesystem::path folder = Global::getFolderSettingPath(isAutosaves ? "autosaves_folder" : "macros_folder");
	std::string searchSnapshot = search;
	bool favoritesOnlySnapshot = favoritesOnly;
	bool invertSortSnapshot = invertSort;
	std::string favoritesSnapshot = Mod::get()->getSavedValue<std::string>(FAVORITE_MACROS_KEY);

	retain();
	std::thread([this, cancel, generation, folder, searchSnapshot, favoritesOnlySnapshot, invertSortSnapshot, favoritesSnapshot] {
		std::shared_ptr<const MacroIndexSnapshot> snapshot;
		try { snapshot = sharedMacroIndex(folder); }
		catch (...) { snapshot = std::make_shared<MacroIndexSnapshot>(); }
		std::unordered_set<std::string> favoriteIDs = parseFavoriteIDs(favoritesSnapshot);

		auto const& entries = snapshot->entries;
		std::vector<size_t> matches;
		if (!cancel->load()) matches = snapshot->index.find(searchSnapshot, [&](size_t i) {
			return !cancel->load() && entries[i].searchName.find(searchSnapshot) != std::string::npos &&
				(!favoritesOnlySnapshot || favoriteIDs.contains(macroPathID(entries[i].path)));
		});
		if (invertSortSnapshot) std::reverse(matches.begin(), matches.end());

		std::vector<MacroListEntry> batch;
		batch.reserve(kMacroListBatchSize);

		auto flushBatch = [&] {
			if (batch.empty())
				return;

			{
				std::lock_guard<std::mutex> lock(listLoadMutex);
				if (cancel->load()) return;
				pendingMacroEntries.insert(pendingMacroEntries.end(), batch.begin(), batch.end());
			}
			batch.clear();

			Loader::get()->queueInMainThread([this, cancel, generation] {
				if (listLoadCancel == cancel && listLoadGeneration == generation)
					drainPendingListEntries();
			});
		};

		for (auto id : matches) {
			if (cancel->load())
				break;
			batch.push_back(entries[id]);

			if (batch.size() >= kMacroListBatchSize)
				flushBatch();
		}

		flushBatch();

		Loader::get()->queueInMainThread([this, cancel, generation] {
			if (listLoadCancel == cancel && listLoadGeneration == generation) {
				finishBackgroundListLoad();
			}
			release();
		});
	}).detach();
}

void LoadMacroLayer::drainPendingListEntries() {
	if (!listLoadCancel)
		return;

	std::vector<MacroListEntry> batch;
	{
		std::lock_guard<std::mutex> lock(listLoadMutex);
		batch.swap(pendingMacroEntries);
	}

	if (batch.empty())
		return;

	loadedMacroEntries.insert(
		loadedMacroEntries.end(),
		std::make_move_iterator(batch.begin()),
		std::make_move_iterator(batch.end())
	);
	appendLoadedListEntries();
}

void LoadMacroLayer::finishBackgroundListLoad() {
	drainPendingListEntries();
	listLoadInProgress = false;
	hideLoadingScreen();
	updateDynamicListLayout();
	queuedRefresh = false;
	if (loadedMacroEntries.empty()) {
		CCLabelBMFont* lbl = CCLabelBMFont::create(isAutosaves ? "No Autosaves" : "No Macros", "bigFont.fnt");
		lbl->setPosition({kMacroListOffsetX, kMacroListOffsetY});
		lbl->setScale(0.5f);
		lbl->setOpacity(100);
		lbl->setID("no-macros-label");
		menu->addChild(lbl, 3);
	}
}

void LoadMacroLayer::onExit() {
	unschedule(schedule_selector(LoadMacroLayer::requestSearch));
	cancelBackgroundListLoad();
	xdb::Popup<geode::Popup*, geode::Popup*, bool>::onExit();
}

void LoadMacroLayer::rebuildListFromLoaded(bool refresh, float prevScroll) {
	clearListNodes();
	allMacros.clear();
	selectedMacros.clear();

	CCNode* listLayer = CCNode::create();
	listLayer->setContentSize({ kMacroListWidth, kMacroListHeight });
	listLayer->setPosition(CCPoint{0.f, 0.f} - (listLayer->getContentSize() / 2.f) + ccp(kMacroListOffsetX, kMacroListOffsetY));
	listLayer->setZOrder(1);
	listLayer->setID("list-layer");
	menu->addChild(listLayer, 1);

	macroScroll = geode::ScrollLayer::create({ kMacroListWidth, kMacroListHeight });
	macroScroll->setPosition(listLayer->getContentSize() / 2.f);
	macroScroll->setTouchEnabled(true);
	macroScroll->enableScrollWheel(true);
	listLayer->addChild(macroScroll);

	macroListMenu = CCMenu::create();
	macroListMenu->setPosition({ 0.f, 0.f });
	macroListMenu->setAnchorPoint({ 0.f, 0.f });
	macroListMenu->setContentSize({ kMacroListWidth, kMacroListHeight });
	macroListMenu->setTouchPriority(menu ? menu->getTouchPriority() - 1 : -129);
	macroScroll->m_contentLayer->addChild(macroListMenu);
	schedule(schedule_selector(LoadMacroLayer::updateListCulling));

	CCScale9Sprite* listBackground = CCScale9Sprite::create(WINDOW_BG, { 0, 0, 80, 80 });
	listBackground->setScale(0.7f);
	listBackground->setColor({ 0,0,0 });
	listBackground->setOpacity(75);
	listBackground->setPosition(ccp(kMacroListOffsetX, kMacroListOffsetY));
	listBackground->setContentSize({ 461.1f, 255.1f });
	listBackground->setID("background");
	menu->addChild(listBackground, -1);

	macroScrollbar = Scrollbar::create(macroScroll);
	if (macroScrollbar) {
		macroScrollbar->setID("scrollbar");
		menu->addChild(macroScrollbar, 2);
		geobot::scrollui::align(macroScroll, macroScrollbar);
	}

	appendLoadedListEntries();
	updateDynamicListLayout(prevScroll, refresh);
}

void LoadMacroLayer::appendLoadedListEntries() {
	if (!macroScroll || !macroListMenu)
		rebuildListFromLoaded(queuedRefresh, queuedScroll);
	if (!macroScroll || !macroListMenu)
		return;

	bool selectAllWasOn = !isMerge && selectAllToggle && selectAllToggle->isToggled();
	cocos2d::ccColor3B color = Mod::get()->getSettingValue<cocos2d::ccColor3B>("background_color");
	cocos2d::ccColor3B color1 = ccc3(std::max(0, color.r - 70), std::max(0, color.g - 70), std::max(0, color.b - 70));
	cocos2d::ccColor3B color2 = ccc3(std::max(0, color.r - 55), std::max(0, color.g - 55), std::max(0, color.b - 55));

	while (allMacros.size() < loadedMacroEntries.size()) {
		size_t index = allMacros.size();
		auto const& macro = loadedMacroEntries[index];

		CCLayerColor* rowBg = CCLayerColor::create(ccc4(0, 0, 0, 95), kMacroListWidth, kMacroRowHeight);
		rowBg->setColor((index % 2 == 0) ? color1 : color2);
		rowBg->setAnchorPoint({ 0.f, 0.f });
		rowBg->setID(fmt::format("macro-row-bg-{}", index).c_str());
		macroListMenu->addChild(rowBg, -1);

		MacroCell* cell = MacroCell::create(macro.path, macro.name, macro.date, menuLayer, mergeLayer, static_cast<CCLayer*>(this));
		cell->setContentSize({ kMacroListWidth, kMacroRowHeight });
		cell->setAnchorPoint({ 0.f, 0.f });
		cell->setID(fmt::format("macro-cell-{}", index).c_str());
		macroListMenu->addChild(cell);

		if (!isMerge && selectAllWasOn) {
			cell->toggler->toggle(true);
			selectedMacros.push_back(cell);
		}

		allMacros.push_back(cell);
	}

	updateDynamicListLayout(queuedScroll, queuedRefresh);
	if (queuedRefresh && macroScroll && macroScroll->m_contentLayer->getContentSize().height - macroScroll->getContentSize().height >= queuedScroll)
		queuedRefresh = false;
}

void LoadMacroLayer::updateDynamicListLayout(float prevScroll, bool restoreScroll) {
	if (!macroScroll || !macroScroll->m_contentLayer || !macroListMenu)
		return;

	float viewHeight = macroScroll->getContentSize().height;
	float previousContentHeight = macroScroll->m_contentLayer->getContentSize().height;
	float previousScroll = macroScroll->m_contentLayer->getPositionY();
	float contentHeight = std::max(viewHeight, kMacroRowHeight * static_cast<float>(allMacros.size()));
	macroScroll->m_contentLayer->setAnchorPoint({ 0.f, 0.f });
	macroScroll->m_contentLayer->setContentSize({ kMacroListWidth, contentHeight });
	macroListMenu->setContentSize({ kMacroListWidth, contentHeight });

	if (macroCountLbl)
		macroCountLbl->setString(fmt::format("{} Macros", allMacros.size()).c_str());

	for (size_t i = 0; i < allMacros.size(); i++) {
		float y = contentHeight - kMacroRowHeight * static_cast<float>(i + 1);
		allMacros[i]->setPosition({ 0.f, y });
		if (auto* rowBg = typeinfo_cast<CCLayerColor*>(macroListMenu->getChildByID(fmt::format("macro-row-bg-{}", i).c_str())))
			rowBg->setPosition({ 0.f, y });
	}

	float distance = restoreScroll ? prevScroll : geobot::scrollui::offsetFromTop(previousScroll, viewHeight, previousContentHeight);
	macroScroll->m_contentLayer->setPositionY(geobot::scrollui::positionFromTop(distance, viewHeight, contentHeight));
	geobot::scrollui::refresh(macroScroll, macroScrollbar);

	updateListCulling();
}

void LoadMacroLayer::updateListCulling(float) {
	if (!macroScroll || !macroListMenu)
		return;

	CCPoint viewBottomLeft = macroScroll->convertToWorldSpace({ 0.f, 0.f });
	float viewBottom = viewBottomLeft.y;
	float viewTop = macroScroll->convertToWorldSpace({0.f, macroScroll->getContentSize().height}).y;

	for (size_t i = 0; i < allMacros.size(); i++) {
		MacroCell* cell = allMacros[i];
		if (!cell)
			continue;

		CCPoint rowBottomLeft = macroListMenu->convertToWorldSpace(cell->getPosition());
		float rowTop = macroListMenu->convertToWorldSpace(cell->getPosition() + CCPoint{0.f, kMacroRowHeight}).y;
		bool visible = rowBottomLeft.y < viewTop && rowTop > viewBottom;
		cell->setVisible(visible);
		if (cell->menu)
			cell->menu->setEnabled(visible);

		if (auto* rowBg = typeinfo_cast<CCLayerColor*>(macroListMenu->getChildByID(fmt::format("macro-row-bg-{}", i).c_str())))
			rowBg->setVisible(visible);
	}
}

MacroCell* MacroCell::create(std::filesystem::path path, std::string name, std::time_t date, geode::Popup* menuLayer, geode::Popup* mergeLayer, CCLayer* loadLayer) {
	MacroCell* ret = new MacroCell();
	if (!ret->init(path, name, date, menuLayer, mergeLayer, loadLayer)) {
		delete ret;
		return nullptr;
	}

	ret->autorelease();
	return ret;
}

bool MacroCell::init(std::filesystem::path path, std::string name, std::time_t date, geode::Popup* menuLayer, geode::Popup* mergeLayer, CCLayer* loadLayer) {

	this->path = path;
	this->date = date;
	this->name = name;
	this->menuLayer = menuLayer;
	this->mergeLayer = mergeLayer;
	this->loadLayer = loadLayer;
	this->isMerge = mergeLayer != nullptr;

	bool autosave = false;

	size_t pos = name.find('_');
	if (pos != std::string::npos) {
		std::string firstPart = name.substr(0, pos);
		std::string secondPart = name.substr(pos + 1);
		if (firstPart == "autosave") {
			pos = secondPart.find('_');
			if (pos != std::string::npos) {
				std::string str = secondPart.substr(pos + 1);

				if (std::all_of(str.begin(), str.end(), ::isdigit)) {
					autosave = true;
					this->name = secondPart.substr(0, pos);
				}
			}
		}
	}

	menu = CCMenu::create();
	menu->setPosition({0, 0});
	addChild(menu);

	CCLabelBMFont* lbl = CCLabelBMFont::create(this->name.c_str(), "chatFont.fnt");
	lbl->limitLabelWidth(isMerge ? 194.f : 174.f, 0.8f, 0.01f);
	lbl->setAnchorPoint({ 0, 0.5 });
	lbl->updateLabel();
	addChild(lbl);

	lbl->setPosition({ 10, 23 });

#ifdef GEODE_IS_WINDOWS
	std::string subText = Utils::formatTime(date) + " | ";

	subText += autosave ? "Auto Save" : path.extension().string();

	lbl = CCLabelBMFont::create(subText.c_str(), "chatFont.fnt");
#else
	std::string subText = autosave ? "Auto Save" : path.extension().string();

	lbl = CCLabelBMFont::create(subText.c_str(), "chatFont.fnt");
#endif

	lbl->setPosition({ 10, 9 });
	lbl->setScale(0.55f);
	lbl->setSkewX(2);
	lbl->setAnchorPoint({ 0, 0.5 });
	lbl->setOpacity(80);
	addChild(lbl);

	std::string btnText = isMerge ? "Merge" : "Load";

	ButtonSprite* spr = ButtonSprite::create(btnText.c_str());
	spr->setScale(isMerge ? 0.5425f : 0.62f);
	CCMenuItemSpriteExtra* btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(MacroCell::onLoad));
	btn->setPosition(ccp(isMerge ? 277.26f : 288.26f, 17.5f));
	menu->addChild(btn);

	CCSprite* spr2 = CCSprite::createWithSpriteFrameName("GJ_trashBtn_001.png");
	spr2->setScale(0.485f);
	btn = CCMenuItemSpriteExtra::create(
		spr2,
		this,
		menu_selector(MacroCell::onDelete)
	);
	btn->setPosition(ccp(246, 17.5f));

	if (!isMerge)
		menu->addChild(btn);

	CCSprite* spriteOn = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
	CCSprite* spriteOff = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");

	toggler = CCMenuItemToggler::create(spriteOff, spriteOn, this, menu_selector(MacroCell::onSelect));
	toggler->setScale(0.485f);
	toggler->setPosition({ 220, 17.5 });

	if (!isMerge)
		menu->addChild(toggler);

	if (!isMerge) {
		LoadMacroLayer* layer = static_cast<LoadMacroLayer*>(loadLayer);
		favoriteToggle = CCMenuItemToggler::create(
			createFavoriteSprite(false),
			createFavoriteSprite(true),
			this,
			menu_selector(MacroCell::onFavorite)
		);
		favoriteToggle->setScale(0.42f);
		favoriteToggle->setPosition({ 196, 17.5f });
		favoriteToggle->setID("favorite-toggle");
		favoriteToggle->toggle(layer->isFavorite(path));
		menu->addChild(favoriteToggle);
	}

	return true;
}

void MacroCell::handleLoad() {
	auto& g = Global::get();
	
	Macro newMacro;
	Macro oldMacro = g.macro;

	if (path.extension() == ".xd") {
		if (!Macro::loadXDFile(path)) {
			if (!isMerge)
				return FLAlertLayer::create("Error", "There was an error loading this macro. ID: 45", "Ok")->show();
			else
				return;
		}

		newMacro = g.macro;

		if (isMerge)
			g.macro = oldMacro;
	}
	else {
		std::ifstream f(path.string(), std::ios::binary);
		if (!f.is_open()) {
			if (!isMerge)
				return FLAlertLayer::create("Error", "There was an error loading this macro. ID: 451", "Ok")->show();
			return;
		}

		f.seekg(0, std::ios::end);
		std::streamoff end = f.tellg();
		if (end <= 0) {
			f.close();
			if (!isMerge)
				return FLAlertLayer::create("Error", "There was an error loading this macro. ID: 452", "Ok")->show();
			return;
		}
		f.seekg(0, std::ios::beg);

        if (path.extension() == ".gbpath" && end > 32 * 1024 * 1024) {
            if (!isMerge) FLAlertLayer::create("Error", "GBPATH file exceeds size limit.", "OK")->show();
            return;
        }
		size_t fileSize = static_cast<size_t>(end);
		std::vector<std::uint8_t> macroData(fileSize);

		f.read(reinterpret_cast<char*>(macroData.data()), static_cast<std::streamsize>(fileSize));
		if (!f) {
			f.close();
			if (!isMerge)
				return FLAlertLayer::create("Error", "There was an error loading this macro. ID: 453", "Ok")->show();
			return;
		}
		f.close();

		try {
            if (path.extension() == ".gbpath") {
                newMacro = geobot::pathfinding::importFile(macroData);
            } else {
#ifdef GEODE_IS_WINDOWS
			if (!importMacroWithSEH(newMacro, macroData)) {
				if (!isMerge)
					return FLAlertLayer::create("Error", "There was an error loading this macro. ID: 455", "Ok")->show();
				return;
			}
#else
			newMacro = Macro::importData(macroData);
#endif
            }
		}
		catch (...) {
			if (!isMerge)
				return FLAlertLayer::create("Error", "There was an error loading this macro. ID: 454", "Ok")->show();
			return;
		}
	}

	if (isMerge) {
		bool players[2] = { true, true };
		bool p1 = static_cast<LoadMacroLayer*>(loadLayer)->p1Toggle->isToggled();
		bool p2 = static_cast<LoadMacroLayer*>(loadLayer)->p2Toggle->isToggled();

		if (p1)
			players[1] = false;
		else if (p2)
			players[0] = false;

		if (mergeLayer) {
			typeinfo_cast<MacroEditLayer*>(mergeLayer)->mergeMacro(newMacro.inputs, players, static_cast<LoadMacroLayer*>(loadLayer)->owToggle->isToggled());
			loadLayer->keyBackClicked();
		}

		return;
	}

	g.macro = newMacro;
	Macro::preparePlayback();
	g.restart = true;
	g.macro.canChangeFPS = false;

    g.macro.geobotMacro = g.macro.botInfo.name == "geobot";

	// Capture member variables before keyBackClicked() frees 'this' via recursive child cleanup.
	geode::Popup* capturedMenuLayer = menuLayer;
	bool isXdMacro = path.extension() == ".xd";

	loadLayer->keyBackClicked();

	RecordLayer* newLayer = nullptr;

	if (RecordLayer* layer = typeinfo_cast<RecordLayer*>(capturedMenuLayer)) {
		layer->onClose(nullptr);
		newLayer = RecordLayer::openMenu(true);
	}

	if (!newLayer) newLayer = g.layer != nullptr ? static_cast<RecordLayer*>(g.layer) : nullptr;
	if (newLayer) newLayer->updateTPS();

	if (!PlayLayer::get() && g.state != state::playing)
		Macro::togglePlaying();
	else if (g.state == state::recording) {
		if (newLayer) {
			newLayer->recording->toggle(Global::get().state != state::recording);
			newLayer->toggleRecording(nullptr);
		}
		else {
			RecordLayer* layer = RecordLayer::create();
			layer->toggleRecording(nullptr);
			layer->onClose(nullptr);
		}
	}

	if (isXdMacro)
		FLAlertLayer::create("Warning", "<cl>.xd</c> extension macros may not function correctly in this version.", "Ok")->show();

	Notification::create("Macro Loaded", NotificationIcon::Success)->show();
}

void MacroCell::onLoad(CCObject*) {
	dismissMacroSearchKeyboard(static_cast<LoadMacroLayer*>(loadLayer));
	if (Global::get().macro.inputs.empty() || isMerge)
		return handleLoad();

	geode::createQuickPopup(
		"Warning",
		"Replace the current <cy>" + std::to_string(Global::get().macro.inputs.size()) + "</c> macro actions?",
		"Cancel", "Yes",
		[this](auto, bool btn2) {
			if (btn2) {
				this->handleLoad();
			}
		}
	);

}

void MacroCell::onDelete(CCObject*) {
	geode::createQuickPopup(
		"Warning",
		"Are you sure you want to <cr>delete</c> this macro? (\"<cl>" + name + "</c>\")",
		"Cancel", "Yes",
		[this](auto, bool btn2) {
			if (btn2) {
				this->deleteMacro(true);
			}
		}
	);
}

void MacroCell::deleteMacro(bool reload) {
	std::error_code ec;
	std::filesystem::remove(path, ec);
	if (ec) {
		return FLAlertLayer::create("Error", "There was an error deleting this macro. ID: 7", "Ok")->show();
	}
	else {
		geobot::macroindex::invalidate(path.parent_path());
		static_cast<LoadMacroLayer*>(loadLayer)->setFavorite(path, false);
		if (reload) {
			static_cast<LoadMacroLayer*>(loadLayer)->reloadList();
			Notification::create("Macro Deleted", NotificationIcon::Success)->show();
		}
		this->removeFromParentAndCleanup(true);
	}
}

void MacroCell::onSelect(CCObject*) {
	dismissMacroSearchKeyboard(static_cast<LoadMacroLayer*>(loadLayer));
	selectMacro(true);
}

void MacroCell::onFavorite(CCObject*) {
	LoadMacroLayer* layer = static_cast<LoadMacroLayer*>(loadLayer);
	bool favorite = !favoriteToggle->isToggled();
	layer->setFavorite(path, favorite);

	// Removing a favorite while the filter is active should remove it from the list.
	if (!favorite && layer->favoritesOnly)
		layer->reloadList(0);
}

void MacroCell::selectMacro(bool single) {
	LoadMacroLayer* layer = static_cast<LoadMacroLayer*>(loadLayer);
	std::vector<MacroCell*>& selectedMacros = layer->selectedMacros;

	auto it = std::remove(selectedMacros.begin(), selectedMacros.end(), this);

	if (it != selectedMacros.end()) {
		selectedMacros.erase(it, selectedMacros.end());
		if (single) layer->selectAllToggle->toggle(false);
	}
	else
		selectedMacros.push_back(this);

	if (selectedMacros.size() == layer->allMacros.size() && single)
		layer->selectAllToggle->toggle(true);
}
