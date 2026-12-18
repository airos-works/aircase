/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#pragma once

#include <SupportDefs.h>

namespace aircase {

enum {
	// Commands (menus, buttons, keys).
	kMsgScan			= 'scan',
	kMsgAddByHand		= 'addh',	// the find-or-enter window
	kMsgFilter			= 'filt',	// "type": int32, -1 = all
	kMsgSort			= 'sort',	// "key": int32 SortKey
	kMsgSortDirection	= 'sdir',	// "descending": bool
	kMsgSearchChanged	= 'srch',
	kMsgOpenItem		= 'open',	// "id": string
	kMsgCloseItem		= 'clos',
	kMsgDetailClosed	= 'dcls',	// the closing animation ended
	kMsgRemoveItem		= 'remv',	// "id"
	kMsgRefreshItem		= 'rfsh',	// "id": fetch the details again
	kMsgAbout			= 'abut',
	kMsgDiscogs			= 'dcgs',	// the Discogs account window
	kMsgSetDiscogsToken	= 'dtok',	// "token": to the application and librarian
	kMsgTick			= 'tick',	// animation frames
	kMsgTurnPage		= 'turn',	// "page": int32 (a phone shows one page)

	// Library notifications, sent to the windows by the application.
	kMsgItemAdded		= 'iadd',	// "id"
	kMsgItemChanged		= 'ichg',	// "id"
	kMsgItemRemoved		= 'irem',	// "id"

	// Edits from the pages of an opened item.
	kMsgUserDataEdited	= 'uded',	// "id", "field", "value"

	// The librarian thread: requests ...
	kMsgFindCode		= 'fcod',	// "code", "token": int32
	kMsgFindText		= 'ftxt',	// "title", "creator", "type", "token"
	kMsgCompleteItem	= 'comp',	// "item": JSON, "token"
	// ... and its answers (to the request's reply target).
	kMsgCandidates		= 'cand',	// "token", "candidates": JSON array, "error"
	kMsgItemReady		= 'redy',	// "token", "item": JSON, "error"

	// Asks the application to add or update an item ("item": JSON);
	// "notify": a messenger to tell kMsgItemAdded.
	kMsgStoreItem		= 'stor',

	// Scripting for tests (hey airCase <code> with ...). Replies carry
	// "result" (string).
	kScriptAddCode		= 'acBC',	// "code": look up and add
	kScriptScanFile		= 'acSF',	// "path": scan a picture file
	kScriptOpenIndex	= 'acOP',	// "index": int32 on the shelf
	kScriptClose		= 'acCL',
	kScriptFilter		= 'acFT',	// "type": int32
	kScriptSort			= 'acSO',	// "key": int32, "descending": bool
	kScriptState		= 'acST',	// replies with the state as JSON
	kScriptOpenScanner	= 'acSC',
	kScriptPageTab		= 'acTB',	// "tab": int32
	kScriptScroll		= 'acSR',	// "y": float
	kScriptRenderFrame	= 'acRF',	// "progress" float, "closing" bool, "path"
	kScriptAddSearch	= 'acAS',	// "title", "creator", "type" (key):
									// add the best match
};

}	// namespace aircase
