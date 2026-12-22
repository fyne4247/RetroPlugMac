#pragma once

#include <memory>
#include "Menu.h"
#include "FileDialog.h"

using DialogRequestPtr = std::shared_ptr<DialogRequest>;

class ViewWrapper {
private:
	std::unique_ptr<Menu> _menu;
	DialogRequestPtr _dialogRequest = nullptr;

public:
	std::string keyHint;

	ViewWrapper() {}
	~ViewWrapper() {}

	void requestDialog(DialogRequestPtr request) {
		_dialogRequest = request;
	}

	DialogRequestPtr fetchDialogRequest() {
		DialogRequestPtr req = _dialogRequest;
		_dialogRequest = nullptr;
		return req;
	}

	void requestMenu(Menu* menu) {
		_menu.reset(menu);
	}

	Menu* fetchMenu() {
		return _menu.release();
	}
};
