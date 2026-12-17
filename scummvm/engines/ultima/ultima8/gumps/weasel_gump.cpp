/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "ultima/ultima8/gumps/weasel_gump.h"
#include "ultima/ultima8/gumps/weasel_dat.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/kernel/mouse.h"
#include "ultima/ultima8/gumps/widgets/button_widget.h"
#include "ultima/ultima8/gumps/widgets/text_widget.h"
#include "ultima/ultima8/gumps/movie_gump.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/audio/audio_process.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/item_factory.h"
#include "ultima/ultima8/gfx/shape_info.h"
#ifdef TEMPLAR
#include "game/templar-search.h"
#endif

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(WeaselGump)

static const uint16 WEASEL_CANT_BUY_SFXNO = 0xb0;
static const int WEASEL_FONT = 6;
static const int WEASEL_SHAPE_TOP = 22;

enum WeaselUiElements {
	kBtnLeft = 0,
	kBtnBlank = 1,
	kBtnRight = 2,
	kBtnYes = 3,
	kBtnNo = 4,
	kBtnBuy = 5,
	kBtnAmmo = 6,
	kBtnWeapons = 7,
	kBtnExit = 8,
	kTxtCredits = 9,
	kIconItem = 10,
	kTxtItemName = 11,
	kTxtItemCost = 12,
	kTxtItemPurch = 13,
	kTxtItemOwned = 14,
	kTxtQuestion = 15
#ifdef TEMPLAR
	, kTxtQuestion2 = 16
#endif
};
// Coords and shapes for above list of buttons
static const int WEASEL_BTN_X[] = { 14,  76, 138,  18, 113,  20,  19,  19,  44};
static const int WEASEL_BTN_Y[] = {213, 213, 213, 237, 237, 280, 319, 319, 368};
static const int WEASEL_BTN_SHAPES[] = {13, 26, 14, 16, 15, 28, 27, 83, 29};
#ifdef TEMPLAR
// CRUSADER.EXE 13e0:005c places the buttons here (the frames have no
// offsets); ScummVM's table was 1 px off for most of them.
static const int CRU_WEASEL_BTN_X[] = { 15,  76, 137,  17, 114,  20,  19,  19,  45};
static const int CRU_WEASEL_BTN_Y[] = {212, 212, 212, 237, 237, 280, 320, 320, 367};
#endif

static const char *const FIRST_INTRO_MOVIE = "17A";
static const char *const INTRO_MOVIES[] = {"18A", "18B", "18C"};
static const char *const BUYMORE_MOVIES[] = {"21A", "21B"};
static const char *const CONFIRM_BUY_MOVIES[] = {"21A", "21B"};
static const char *const CANCELLED_PURCHASE_MOVIES[] = {"19C", "19D"};
static const char *const COMPLETED_PURCHASE_MOVIES[] = {"21C", "21D"};
static const char *const INSUFFICIENT_FUND_MOVIES[] = {"20C", "20D"};
#ifdef TEMPLAR
// 13e0:0e9a (lists at 1478:5f0f): after No to the purchase question.
static const char *const CRU_CANCELLED_MOVIES[] = {"21E", "21F"};
#endif


namespace {
// A small container gump that doesn't do anything except pass notifications to the parent
class WeaselUIContainerGump : public Gump {
	void ChildNotify(Gump *child, uint32 message) override {
		_parent->ChildNotify(child, message);
	}
};

static void _closeIfExists(Gump *gump) {
	if (gump)
		gump->Close();
}

static const char *_getRandomMovie(const char *const *movies, int nmovies) {
	Common::RandomSource &rs = Ultima8Engine::get_instance()->getRandomSource();
	int offset = rs.getRandomNumber(nmovies - 1);
	return movies[offset];
}
}

bool WeaselGump::_playedIntroMovie = false;

WeaselGump::WeaselGump(uint16 level)
	: ModalGump(0, 0, 640, 480), _credits(0), _level(level),
	  _state(kWeaselStart), _curItem(0), _ammoMode(false), _curItemCost(1),
	  _curItemShape(0), _ui(nullptr), _movie(nullptr), _weaselDat(nullptr) {
	Mouse *mouse = Mouse::get_instance();
	mouse->pushMouseCursor(Mouse::MOUSE_HAND);
}

WeaselGump::~WeaselGump() {
}


void WeaselGump::Close(bool no_del) {
	Mouse *mouse = Mouse::get_instance();
	mouse->popMouseCursor();
	ModalGump::Close(no_del);
}

void WeaselGump::InitGump(Gump *newparent, bool take_focus) {
	ModalGump::InitGump(newparent, take_focus);

	GumpShapeArchive *shapeArchive = GameData::get_instance()->getGumps();

	const Shape *top = shapeArchive->getShape(WEASEL_SHAPE_TOP);
	const Shape *midhi = shapeArchive->getShape(WEASEL_SHAPE_TOP + 1);
	const Shape *midlo = shapeArchive->getShape(WEASEL_SHAPE_TOP + 2);
	const Shape *bot = shapeArchive->getShape(WEASEL_SHAPE_TOP + 3);

	if (!top || !midhi || !midlo || !bot) {
		error("Couldn't load shapes for weasel");
		return;
	}

	const ShapeFrame *tFrame = top->getFrame(0);
	const ShapeFrame *mhFrame = midhi->getFrame(0);
	const ShapeFrame *mlFrame = midlo->getFrame(0);
	const ShapeFrame *bFrame = bot->getFrame(0);
	if (!tFrame || !mhFrame || !mlFrame || !bFrame) {
		error("Couldn't load shape frames for weasel");
		return;
	}

	_ui = new WeaselUIContainerGump();
	_ui->setDims(Common::Rect32(0, 0, mhFrame->_width,
					  tFrame->_height + mhFrame->_height + mlFrame->_height + bFrame->_height));
	_ui->InitGump(this, false);
#ifdef TEMPLAR
	// 13e0:005c: the 211x438 panel is centred, then raised 15 px so it
	// clears the HUD: (214, 6) on a 640x480 screen.
	_ui->Move((_dims.width() - (_ui->getDims().width() + 1)) / 2,
	          (_dims.height() - (_ui->getDims().height() + 1)) / 2 - 15);
#else
	_ui->setRelativePosition(CENTER);
#endif

	Gump *tGump = new Gump(3, 0, tFrame->_width, tFrame->_height);
	tGump->SetShape(top, 0);
	tGump->InitGump(_ui, false);
	Gump *mhGump = new Gump(0, tFrame->_height, mhFrame->_width, mhFrame->_height);
	mhGump->SetShape(midhi, 0);
	mhGump->InitGump(_ui, false);
	Gump *mlGump = new Gump(5, tFrame->_height + mhFrame->_height, mlFrame->_width, mlFrame->_height);
	mlGump->SetShape(midlo, 0);
	mlGump->InitGump(_ui, false);
	Gump *bGump = new Gump(9, tFrame->_height + mhFrame->_height + mlFrame->_height, bFrame->_width, bFrame->_height);
	bGump->SetShape(bot, 0);
	bGump->InitGump(_ui, false);

	for (int i = 0; i < ARRAYSIZE(WEASEL_BTN_X); i++) {
		uint32 buttonShapeNum = WEASEL_BTN_SHAPES[i];
		const Shape *buttonShape = shapeArchive->getShape(buttonShapeNum);
		if (!buttonShape) {
			error("Couldn't load shape for weasel button %d", i);
			return;
		}

		const ShapeFrame *buttonFrame = buttonShape->getFrame(0);
		if (!buttonFrame || buttonShape->frameCount() != 2) {
			error("Couldn't load shape frame for weasel button %d", i);
			return;
		}

		FrameID frame_up(GameData::GUMPS, buttonShapeNum, 0);
		FrameID frame_down(GameData::GUMPS, buttonShapeNum, 1);
#ifdef TEMPLAR
		Gump *widget = new ButtonWidget(CRU_WEASEL_BTN_X[i], CRU_WEASEL_BTN_Y[i], frame_up, frame_down, false);
#else
		Gump *widget = new ButtonWidget(WEASEL_BTN_X[i], WEASEL_BTN_Y[i], frame_up, frame_down, false);
#endif
		widget->InitGump(_ui, false);
		widget->SetIndex(i);
		// some buttons start hidden, the browsingMode() call below does that.
	}

	MainActor *av = getMainActor();
	assert(av);
	Item *item = av->getFirstItemWithShape(0x4ed, true);
	if (item)
		_credits = item->getQuality();

	_weaselDat = GameData::get_instance()->getWeaselDat(_level);
	if (!_weaselDat || _weaselDat->getNumItems() == 0)
		Close();
}

Gump *WeaselGump::playMovie(const Common::String &filename) {
#ifdef TEMPLAR
	Templar::logEvent("weasel movie %s", filename.c_str());
#endif
	MovieGump *gump = MovieGump::CruMovieViewer(filename, 600, 450, nullptr, this, 0);
	if (!gump) {
		warning("Couldn't load flic %s", filename.c_str());
		return nullptr;
	}
	gump->CreateNotifier();
	return gump;
}

void WeaselGump::run() {
	ModalGump::run();
	// Don't do much while a movie is playing.
	if (_movie)
		return;
	_ui->UnhideGump();
	switch (_state) {
		case kWeaselStart:
			_state = kWeaselShowIntro;
			break;
		case kWeaselShowIntro: {
#ifdef TEMPLAR
			// 13e0:0e9a: 17A the first time any shop opens in a run (1478:5f2f),
			// whatever the level; 18A-C after that.
			if (!_playedIntroMovie) {
#else
			if (_level == 2 && !_playedIntroMovie) {
#endif
				_movie = playMovie(FIRST_INTRO_MOVIE);
				_playedIntroMovie = true;
			} else {
				_movie = playMovie(_getRandomMovie(INTRO_MOVIES, ARRAYSIZE(INTRO_MOVIES)));
			}
			_state = kWeaselBrowsing;
			browsingMode(true);
			break;
		}
		case kWeaselCheckBuyMoreMovie:
			_movie = playMovie(_getRandomMovie(BUYMORE_MOVIES, ARRAYSIZE(BUYMORE_MOVIES)));
			_state = kWeaselCheckBuyMoreText;
			break;
		case kWeaselCheckBuyMoreText:
			checkBuyMore();
			break;
		case kWeaselClosing:
			Close();
			break;
		case kWeaselConfirmPurchaseMovie:
			_movie = playMovie(_getRandomMovie(CONFIRM_BUY_MOVIES, ARRAYSIZE(CONFIRM_BUY_MOVIES)));
			_state = kWeaselConfirmPurchaseText;
			break;
		case kWeaselConfirmPurchaseText:
			confirmPurchase();
			break;
		case kWeaselCancelledPurchaseMovie:
#ifdef TEMPLAR
			// 13e0:0e9a state 3: after No to the purchase, 21E/21F, then
			// "Do you want anything else?" (state 8), not straight back to
			// browsing with the 19C/19D leaving movie.
			_movie = playMovie(_getRandomMovie(CRU_CANCELLED_MOVIES, ARRAYSIZE(CRU_CANCELLED_MOVIES)));
			_state = kWeaselCheckBuyMoreText;
#else
			browsingMode(true);
			_movie = playMovie(_getRandomMovie(CANCELLED_PURCHASE_MOVIES, ARRAYSIZE(CANCELLED_PURCHASE_MOVIES)));
			_state = kWeaselBrowsing;
#endif
			break;
#ifdef TEMPLAR
		case kWeaselLeaveMovie:
			// 13e0:0e9a state 1: Exit with nothing bought plays 19C/19D, then
			// asks "Do you want anything else?" (state 8).
			_movie = playMovie(_getRandomMovie(CANCELLED_PURCHASE_MOVIES, ARRAYSIZE(CANCELLED_PURCHASE_MOVIES)));
			_state = kWeaselCheckBuyMoreText;
			break;
#endif
		case kWeaselCompletedPurchase:
			_movie = playMovie(_getRandomMovie(COMPLETED_PURCHASE_MOVIES, ARRAYSIZE(COMPLETED_PURCHASE_MOVIES)));
			_state = kWeaselCheckBuyMoreText;
			break;
		case kWeaselInsufficientFunds:
			// TODO: how does it get to this situation?
			_movie = playMovie(_getRandomMovie(INSUFFICIENT_FUND_MOVIES, ARRAYSIZE(INSUFFICIENT_FUND_MOVIES)));
			break;
		case kWeaselBrowsing:
			_ui->UnhideGump();
		default:
			break;
	}
	if (_movie) {
		_ui->HideGump();
	}
}

void WeaselGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	Gump::PaintThis(surf, lerp_factor, scaled);
}

bool WeaselGump::OnKeyDown(int key, int mod) {
	if (Gump::OnKeyDown(key, mod)) return true;

#ifdef TEMPLAR
	// CRUSADER.EXE 13e0:13b6, the shop's key handler: Esc = Exit while
	// browsing and No to a question; Enter/Space = Buy; Tab = ammo/weapons;
	// Y, J or O = Yes and N = No to a question (English, German, French).
	{
		const bool question = (_state == kWeaselConfirmPurchaseText || _state == kWeaselCheckBuyMoreText);
		switch (key) {
		case Common::KEYCODE_ESCAPE:
			if (_state == kWeaselBrowsing)
				onButtonClick(kBtnExit);
			else if (question)
				onButtonClick(kBtnNo);
			return true;
		case Common::KEYCODE_RETURN:
		case Common::KEYCODE_KP_ENTER:
		case Common::KEYCODE_SPACE:
			if (_state == kWeaselBrowsing)
				onButtonClick(kBtnBuy);
			return true;
		case Common::KEYCODE_TAB:
			if (_state == kWeaselBrowsing)
				onButtonClick(_ammoMode ? kBtnWeapons : kBtnAmmo);
			return true;
		case Common::KEYCODE_y:
		case Common::KEYCODE_j:
		case Common::KEYCODE_o:
			if (question)
				onButtonClick(kBtnYes);
			return true;
		case Common::KEYCODE_n:
			if (question)
				onButtonClick(kBtnNo);
			return true;
		default:
			break;
		}
	}
#endif
	// TODO: support more keyboard input
	switch (key) {
		case Common::KEYCODE_LEFT:
			if (_state == kWeaselBrowsing)
				prevItem();
			break;
		case Common::KEYCODE_RIGHT:
			if (_state == kWeaselBrowsing)
				nextItem();
			break;
	}

	return true;
}

void WeaselGump::ChildNotify(Gump *child, uint32 message) {
	ButtonWidget *buttonWidget = dynamic_cast<ButtonWidget *>(child);
	MovieGump *movieGump = dynamic_cast<MovieGump *>(child);
	if (buttonWidget && message == ButtonWidget::BUTTON_CLICK) {
		onButtonClick(child->GetIndex());
	} else if (movieGump && message == Gump::GUMP_CLOSING) {
		// Movie has finished.
		_movie = nullptr;
	}
}

void WeaselGump::onButtonClick(int entry) {
	switch (entry) {
	case kBtnWeapons:
		_ammoMode = false;
		updateForAmmoMode();
		break;
	case kBtnAmmo:
		_ammoMode = true;
		updateForAmmoMode();
		break;
	case kBtnLeft:
		prevItem();
		break;
	case kBtnRight:
		nextItem();
		break;
	case kBtnBuy:
		buyItem();
		break;
	case kBtnExit:
		checkClose();
		break;
	case kBtnYes:
		if (_state == kWeaselConfirmPurchaseText)
			completePurchase();
		else if (_state == kWeaselCheckBuyMoreText) {
#ifdef TEMPLAR
			// 13e0:1098: Yes to "anything else?" goes back to browsing (state
			// 6). ScummVM left the state as it was, so run() asked again.
			_state = kWeaselBrowsing;
#endif
			browsingMode(true);
		}
		break;
	case kBtnNo:
		if (_state == kWeaselConfirmPurchaseText)
			abortPurchase();
		else if (_state == kWeaselCheckBuyMoreText)
			Close();
		break;
	case kBtnBlank:
	default:
		break;
	}
}

void WeaselGump::updateForAmmoMode() {
	Gump *ammobtn = _ui->FindGump(&FindByIndex<kBtnAmmo>);
	Gump *wpnbtn = _ui->FindGump(&FindByIndex<kBtnWeapons>);
	assert(ammobtn && wpnbtn);
	ammobtn->SetVisibility(!_ammoMode);
	wpnbtn->SetVisibility(_ammoMode);
	_curItem = 0;

	_weaselDat = GameData::get_instance()->getWeaselDat(_ammoMode ? 1 : _level);
	if (!_weaselDat || _weaselDat->getNumItems() == 0) {
		Close();
#ifdef TEMPLAR
		return;
#endif
	}

#ifdef TEMPLAR
	// 13e0:0b1c: start on the first listed entry.
	if (!cruListedInShop(_weaselDat->getItems()[0]._shapeNo, _ammoMode ? _level : -1))
		cruStepItem(1);
	else
#endif
	updateItemDisplay();
}


#ifdef TEMPLAR
bool WeaselGump::cruListedInShop(uint16 shape, int level) {
	if (shape == 0x341 && level < 5)
		return false;
	if (shape == 0x340 && level < 6)
		return false;
	return true;
}

Common::String WeaselGump::cruBrowse(bool ammo, int steps) {
	_ammoMode = ammo;
	updateForAmmoMode();
	Common::String out = Common::String::format("0x%X", _curItemShape);
	for (int i = 0; i < steps; i++) {
		nextItem();
		out += Common::String::format(" 0x%X", _curItemShape);
	}
	return out;
}

Common::String WeaselGump::cruBuyAndCancel() {
	const int before = _credits;
	buyItem();
	const int bought = _credits;
	const int n = _purchases.size();
	_state = kWeaselConfirmPurchaseText;
	abortPurchase();
	return Common::String::format("shape 0x%X cost %d: credits %d, after buying %d (%d bought), after No %d",
	                              _curItemShape, _curItemCost, before, bought, n, _credits);
}

void WeaselGump::cruSkipMovie() {
	if (_movie)
		_movie->Close();
	_movie = nullptr;
}

void WeaselGump::cruStepItem(int dir) {
	// 13e0:198b / 1939: step with wrap until an entry that is listed.
	const Common::Array<WeaselDat::WeaselEntry> &items = _weaselDat->getItems();
	const int n = items.size();
	const int level = _ammoMode ? _level : -1;
	for (int i = 0; i < n; i++) {
		_curItem = (_curItem + dir + n) % n;
		if (cruListedInShop(items[_curItem]._shapeNo, level))
			break;
	}
	updateItemDisplay();
}
#endif

void WeaselGump::prevItem() {
#ifdef TEMPLAR
	if (GAME_IS_CRUSADER) {
		cruStepItem(-1);
		return;
	}
#endif
	_curItem--;
	if (_curItem < 0)
		_curItem = _weaselDat->getNumItems() - 1;
	updateItemDisplay();
}

void WeaselGump::nextItem() {
#ifdef TEMPLAR
	if (GAME_IS_CRUSADER) {
		cruStepItem(1);
		return;
	}
#endif
	_curItem++;
	if (_curItem >= _weaselDat->getNumItems())
		_curItem = 0;
	updateItemDisplay();
}

#ifdef TEMPLAR
bool WeaselGump::cruCanBuy(uint16 shape, int cost, int credits, int purchased) {
	// 13e0:174a: refuses when the credits are short (equal is enough).
	if (credits - cost < 0)
		return false;
	// 13e0:166d: what he carries of the shape (a weapon counts 1, anything
	// else its quantity) plus what is bought must stay under the limit:
	// 1 for weapons (family 10), 20 for ammo (family 11) and shape 0x560,
	// 10 for anything else.
	const ShapeInfo *si = GameData::get_instance()->getMainShapes()->getShapeInfo(shape);
	const uint32 family = si ? si->_family : 0;
	int count = purchased;
	MainActor *av = getMainActor();
	const Item *owned = av ? av->getFirstItemWithShape(shape, true) : nullptr;
	if (owned)
		count += (family == ShapeInfo::SF_CRUWEAPON) ? 1 : owned->getQuality();
	int limit = 10;
	if (family == ShapeInfo::SF_CRUAMMO)
		limit = 20;
	else if (family == ShapeInfo::SF_CRUWEAPON)
		limit = 1;
	if (shape == 0x560)
		limit = 20;
	return count < limit;
}
#endif

void WeaselGump::buyItem() {
#ifdef TEMPLAR
	// Templar: the original lets him spend his last credit and stops at the
	// per-item limits (13e0:174a). Not ported: its can-carry test (13e8:00c8).
	if (cruCanBuy(_curItemShape, _curItemCost, _credits, purchasedCount(_curItemShape))) {
#else
	if (_curItemCost < _credits) {
#endif
		_purchases.push_back(_curItemShape);
		_credits -= _curItemCost;
	} else {
		AudioProcess::get_instance()->playSFX(WEASEL_CANT_BUY_SFXNO, 0x80, 0, 0);
	}
	updateItemDisplay();
}

void WeaselGump::confirmPurchase() {
#ifdef TEMPLAR
	// 13e0:07bb state 2: two fixed lines (strings 1478:5f7c, 5f8d).
	setYesNoQuestion("Are you sure you\nwant to buy this?");
#else
	static const char *confirm = "Are you sure you want to buy this?";
	setYesNoQuestion(confirm);
#endif
}

void WeaselGump::checkClose() {
	if (_purchases.size()) {
		_state = kWeaselConfirmPurchaseMovie;
	} else {
#ifdef TEMPLAR
		// 13e0:1098 button 3 with nothing bought: re-read the credits and
		// play the leaving movie (state 1) instead of closing at once.
		MainActor *av = getMainActor();
		const Item *credits = av ? av->getFirstItemWithShape(0x4ed, true) : nullptr;
		_credits = credits ? credits->getQuality() : 0;
		_state = kWeaselLeaveMovie;
#else
		Close();
#endif
	}
}

void WeaselGump::completePurchase() {
	assert(_state == kWeaselConfirmPurchaseText);
	MainActor *av = getMainActor();
	uint16 mapno = av->getMapNum();
	assert(av);
	Item *item = av->getFirstItemWithShape(0x4ed, true);
	if (item)
		item->setQuality(_credits);
	for (const auto &purchase : _purchases) {
		Item *newitem = ItemFactory::createItem(purchase, 0, 0, 0, 0, mapno, 0, true);
		av->addItemCru(newitem, false);
	}
	_state = kWeaselCompletedPurchase;
}

void WeaselGump::checkBuyMore() {
#ifdef TEMPLAR
	// 13e0:07bb state 8: two fixed lines (strings 1478:5fd5, 5fe1).
	setYesNoQuestion("Do you want\nanything else?");
#else
	static const char *buymore = "Do you want anything else?";
	setYesNoQuestion(buymore);
#endif
}

void WeaselGump::setYesNoQuestion(const Common::String &msg) {
	browsingMode(false);
	_closeIfExists(_ui->FindGump(&FindByIndex<kTxtQuestion>));
#ifdef TEMPLAR
	// 13e0:07bb: the question's lines at (25, 90) and (25, 98).
	_closeIfExists(_ui->FindGump(&FindByIndex<kTxtQuestion2>));
	const uint32 nl = msg.findFirstOf('\n');
	const Common::String lines[2] = { nl == Common::String::npos ? msg : Common::String(msg.c_str(), nl),
	                                  nl == Common::String::npos ? Common::String() : Common::String(msg.c_str() + nl + 1) };
	for (int i = 0; i < 2; i++) {
		TextWidget *line = new TextWidget(25, 90 + 8 * i, lines[i], true, WEASEL_FONT);
		line->InitGump(_ui);
		line->SetIndex(i ? kTxtQuestion2 : kTxtQuestion);
	}
#else
	TextWidget *textWidget = new TextWidget(30, 100, msg, true, WEASEL_FONT, 150);
	textWidget->InitGump(_ui);
	textWidget->SetIndex(kTxtQuestion);
#endif
}

void WeaselGump::browsingMode(bool browsing) {
	_ui->UnhideGump();

	updateForAmmoMode();
	updateItemDisplay();

	// Note: all these searches are not super effieient but it's
	// not a time-sensitive function and the search is relatively short
	Gump *yesbtn = _ui->FindGump(&FindByIndex<kBtnYes>);
	Gump *nobtn = _ui->FindGump(&FindByIndex<kBtnNo>);
	Gump *qtxt = _ui->FindGump(&FindByIndex<kTxtQuestion>);

	Gump *buybtn = _ui->FindGump(&FindByIndex<kBtnBuy>);
	Gump *wpnbtn = _ui->FindGump(&FindByIndex<kBtnWeapons>);
	Gump *ammobtn = _ui->FindGump(&FindByIndex<kBtnAmmo>);
	Gump *exitbtn = _ui->FindGump(&FindByIndex<kBtnExit>);
	Gump *blankbtn = _ui->FindGump(&FindByIndex<kBtnBlank>);
	Gump *leftbtn = _ui->FindGump(&FindByIndex<kBtnLeft>);
	Gump *rightbtn = _ui->FindGump(&FindByIndex<kBtnRight>);
	Gump *credtxt = _ui->FindGump(&FindByIndex<kTxtCredits>);
	Gump *nametxt = _ui->FindGump(&FindByIndex<kTxtItemName>);
	Gump *costtxt = _ui->FindGump(&FindByIndex<kTxtItemCost>);
	Gump *purchtxt = _ui->FindGump(&FindByIndex<kTxtItemPurch>);
	Gump *ownedtxt = _ui->FindGump(&FindByIndex<kTxtItemOwned>);
	Gump *icon = _ui->FindGump(&FindByIndex<kIconItem>);

	yesbtn->SetVisibility(!browsing);
	nobtn->SetVisibility(!browsing);
	if (qtxt)
		qtxt->SetVisibility(!browsing);
#ifdef TEMPLAR
	if (Gump *qtxt2 = _ui->FindGump(&FindByIndex<kTxtQuestion2>))
		qtxt2->SetVisibility(!browsing);
#endif

	buybtn->SetVisibility(browsing);
	wpnbtn->SetVisibility(browsing && _ammoMode);
	ammobtn->SetVisibility(browsing && !_ammoMode);
	exitbtn->SetVisibility(browsing);
	blankbtn->SetVisibility(browsing);
	leftbtn->SetVisibility(browsing);
	rightbtn->SetVisibility(browsing);
	credtxt->SetVisibility(browsing);
	nametxt->SetVisibility(browsing);
	costtxt->SetVisibility(browsing);
	purchtxt->SetVisibility(browsing);
	ownedtxt->SetVisibility(browsing);
	icon->SetVisibility(browsing);
}

void WeaselGump::abortPurchase() {
	assert(_state == kWeaselConfirmPurchaseText);
	_state = kWeaselCancelledPurchaseMovie;
	_purchases.clear();
#ifdef TEMPLAR
	// 13e0:1098 (No while asked to confirm): the credits are read again from
	// what he carries (10e8:3d6c). ScummVM kept the reduced count, so after a
	// cancelled purchase the shop offered less than he had.
	MainActor *av = getMainActor();
	const Item *credits = av ? av->getFirstItemWithShape(0x4ed, true) : nullptr;
	_credits = credits ? credits->getQuality() : 0;
#endif
}

int WeaselGump::purchasedCount(uint16 shape) const {
	int count = 0;
	for (const auto &purchase : _purchases) {
		 if (purchase == shape)
			 count++;
	}
	return count;
}

void WeaselGump::updateItemDisplay() {
	const Common::Array<WeaselDat::WeaselEntry> &items = _weaselDat->getItems();

	// should always have the item..
	assert(_curItem < (int)items.size());

	_curItemCost = items[_curItem]._cost;
	_curItemShape = items[_curItem]._shapeNo;

	const ShapeInfo *shapeinfo = GameData::get_instance()->getMainShapes()->getShapeInfo(_curItemShape);
	if (!shapeinfo || !shapeinfo->_weaponInfo) {
		warning("Weasel: no info for shape %d", _curItemShape);
		return;
	}
	const Shape *shape = GameData::get_instance()->getGumps()->getShape(shapeinfo->_weaponInfo->_displayGumpShape);

	_closeIfExists(_ui->FindGump(&FindByIndex<kTxtCredits>));
	_closeIfExists(_ui->FindGump(&FindByIndex<kTxtItemName>));
	_closeIfExists(_ui->FindGump(&FindByIndex<kTxtItemCost>));
	_closeIfExists(_ui->FindGump(&FindByIndex<kTxtItemPurch>));
	_closeIfExists(_ui->FindGump(&FindByIndex<kTxtItemOwned>));
	_closeIfExists(_ui->FindGump(&FindByIndex<kIconItem>));

	Common::String credstr = Common::String::format("Credits:%d", _credits);
#ifdef TEMPLAR
	// 13e0:07bb draws the credits at (29, 56) and the item lines at x 25,
	// y 163/173/183/193; the picture's offset point at (108, 131).
	TextWidget *textWidget = new TextWidget(29, 56, credstr, true, WEASEL_FONT);
#else
	TextWidget *textWidget = new TextWidget(30, 57, credstr, true, WEASEL_FONT);
#endif
	textWidget->InitGump(_ui);
	textWidget->SetIndex(kTxtCredits);

	const ShapeFrame *frame = shape->getFrame(shapeinfo->_weaponInfo->_displayGumpFrame);
#ifdef TEMPLAR
	Gump *icon = new Gump(108 - frame->_xoff, 131 - frame->_yoff, 200, 200);
	icon->SetShape(shape, shapeinfo->_weaponInfo->_displayGumpFrame);
	icon->UpdateDimsFromShape();
#else
	Gump *icon = new Gump(105 - frame->_xoff, 120 - frame->_yoff, 200, 200);
	icon->SetShape(shape, shapeinfo->_weaponInfo->_displayGumpFrame);
	icon->UpdateDimsFromShape();
	icon->setRelativePosition(CENTER);
#endif
	icon->InitGump(_ui, false);
	icon->SetIndex(kIconItem);

	Common::String coststr = Common::String::format("Cost:%d", _curItemCost);
	Common::String purchstr = Common::String::format("Purchased:%02d", purchasedCount(_curItemShape));

	MainActor *av = getMainActor();
	const Item *item = av->getFirstItemWithShape(_curItemShape, true);
	int count = 0;
	if (item) {
		if (shapeinfo->_family == ShapeInfo::SF_CRUWEAPON) {
			count = 1;
		} else {
			count = item->getQuality();
		}
	}
	Common::String ownedstr = Common::String::format("Owned:%02d", count);

#ifdef TEMPLAR
	TextWidget *nametxt = new TextWidget(25, 163, shapeinfo->_weaponInfo->_name, true, WEASEL_FONT);
#else
	TextWidget *nametxt = new TextWidget(27, 161, shapeinfo->_weaponInfo->_name, true, WEASEL_FONT);
#endif
	nametxt->InitGump(_ui, false);
	nametxt->SetIndex(kTxtItemName);
#ifdef TEMPLAR
	TextWidget *costtxt = new TextWidget(25, 173, coststr, true, WEASEL_FONT);
#else
	TextWidget *costtxt = new TextWidget(27, 171, coststr, true, WEASEL_FONT);
#endif
	costtxt->InitGump(_ui, false);
	costtxt->SetIndex(kTxtItemCost);
#ifdef TEMPLAR
	TextWidget *purchtxt = new TextWidget(25, 183, purchstr, true, WEASEL_FONT);
#else
	TextWidget *purchtxt = new TextWidget(27, 181, purchstr, true, WEASEL_FONT);
#endif
	purchtxt->InitGump(_ui, false);
	purchtxt->SetIndex(kTxtItemPurch);
#ifdef TEMPLAR
	TextWidget *ownedtxt = new TextWidget(25, 193, ownedstr, true, WEASEL_FONT);
#else
	TextWidget *ownedtxt = new TextWidget(27, 191, ownedstr, true, WEASEL_FONT);
#endif
	ownedtxt->InitGump(_ui, false);
	ownedtxt->SetIndex(kTxtItemOwned);
}

bool WeaselGump::OnTextInput(int unicode) {
	if (Gump::OnTextInput(unicode)) return true;

	return true;
}

//static
uint32 WeaselGump::I_showWeaselGump(const uint8 *args, unsigned int /*argsize*/) {
	ARG_UINT16(level);

	WeaselGump *gump = new WeaselGump(level);
	gump->InitGump(0);
	gump->setRelativePosition(CENTER);

	return 0;
}

} // End of namespace Ultima8
} // End of namespace Ultima
