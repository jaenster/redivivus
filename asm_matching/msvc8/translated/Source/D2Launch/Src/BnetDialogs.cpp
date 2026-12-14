// The Battle.net dialogs that follow MainMenus' code: the progress dots while
// the launcher connects, the e-mail address prompt, the disconnection screens
// and the e-mail change and password reset forms they lead to. Their own
// object in Game.exe, 00436ac0..004379b9, after MainMenus' last function and
// ahead of CharSel (004379c0). Its .bss, 007799a4..007799e7, follows
// MainMenus' last word (007799a0); its two strings (006d4d9c, 006d4da4)
// follow all of MainMenus' and precede CharSel's (006d4dbc); its .data is a
// language-name copy alone (0070cb88), after MainMenus' data and before
// CharSel's copy (0070cbc4). The Mac build keeps these functions together as
// well, between Launcher's code and CharSel's (002bb344..002bc7be), away from
// MainMenus' (002c1468..002cb38e). No string names the file.

#include "Source/D2Launch/Src/MainMenus.h"
#include "Source/D2Client/D2IniConfigStrc.h"
#include "Source/D2Lang/D2Lang.h"
#include "Source/D2Launch/Launcher.h"
#include "Source/D2Win/D2Win.h"
#include "Source/Fog/Fog.h"
#include "Source/D2Launch/D2Launch.globals.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Launch/D2LaunchRoot.h"
#include "Source/D2Win/D2WinEditBox.h"

#define DEFAULT_SECURITY_COOKIE 0xBB40E64E

static ::D2WinTextBox * gpCtlBnetProgressBar = 0; D2_STATIC_GUARD(gpCtlBnetProgressBar, "gpCtlBnetProgressBar");
static ::D2WinTextBox * gpCtlBnetProgressText = 0; D2_STATIC_GUARD(gpCtlBnetProgressText, "gpCtlBnetProgressText");
static int gbBnetProgressActive = 0; D2_STATIC_GUARD(gbBnetProgressActive, "gbBnetProgressActive");
static HANDLE ghBnetConnectHandle = 0; D2_STATIC_GUARD(ghBnetConnectHandle, "ghBnetConnectHandle");
static unsigned int gbBNetConnectionProgressFlag = {0}; D2_STATIC_GUARD(gbBNetConnectionProgressFlag, "gbBNetConnectionProgressFlag");

namespace D2Launch { namespace MainMenus {

void __stdcall ClearBnetProgressBarAndTimer() {
    gpCtlBnetProgressBar = 0;
    gpCtlBnetProgressText = 0;
}

// 1.14d mac: 002bb3b7
void __stdcall BnetConnectionProgress() {
    char szDots[256];
    int nConnectionState;
    if (!gpCtlBnetProgressBar) {
      return;
    }

    Launcher::gpBNetCallbacks->pfnGetConnectionState(&nConnectionState);
    switch (nConnectionState) {
      case 0:
        gbBnetProgressActive = 0x1433;
      break;
      case 1:
        gbBnetProgressActive = 0x1434;
      break;
      case 2:
        gbBnetProgressActive = 0x1435;
      break;
      case 3:
        gbBnetProgressActive = 0x1436;
      break;
      case 4:
        gbBnetProgressActive = 0x1437;
      break;
      case 5:
        gbBnetProgressActive = 0x1438;
      break;
      case 6:
        gbBnetProgressActive = 0x1439;
      break;
      default:
        gbBnetProgressActive = -1;
    }

    D2Win::Src::D2WinTextBox::ClearAllLines(gpCtlBnetProgressBar);
    if (gbBnetProgressActive >= 0) {
      D2Win::Src::D2WinTextBox::SetText(gpCtlBnetProgressBar, D2Lang::StrTable::strtable::GetLocaleString((uint16_t)gbBnetProgressActive), 0, false, 0);
    }

    DWORD dwTickCount = GetTickCount();
    sprintf(szDots, "%.*s", (int)((dwTickCount - gbBNetConnectionProgressFlag) / 0xfa % 0x14) + 1, "....................");
    D2Win::Src::D2WinTextBox::ClearAllLines(gpCtlBnetProgressText);
    D2Win::Src::D2WinTextBox::SetTextFromAnsiSimple(gpCtlBnetProgressText, szDots);
}

}} // namespace D2Launch::MainMenus

namespace D2Launch {

BOOL __stdcall MainMenuOnPressSkipEmailAddress(D2ControlStrc * pControl) {
    Launcher::gpBNetCallbacks->pfnSendSetEmail("");
    D2Win::Src::D2WinMain::ClearMessageLoopFlag();
    return 1;
}

} // namespace D2Launch

namespace D2Launch { namespace MainMenus {

// 1.14d mac: 002bb861
BOOL __stdcall OnPressConfirmSkipEmailPopup(D2ControlMsg * pControlMsg) {
    int32_t bSingleButtonEscape = 1;
    int32_t bEnableHotkeys = 0;
    OnPress pfnOnPress2 = (OnPress)DismissPopup;
    OnPress pfnOnPress1 = (OnPress)MainMenuOnPressSkipEmailAddress;
    CreateMessageBox(nullptr, D2Lang::StrTable::strtable::GetLocaleString(0x2b5e), 0x2b61, 0x13ef, pfnOnPress1, pfnOnPress2, bEnableHotkeys, bSingleButtonEscape);
    return 1;
}

// Edit-box change callback installed via D2WINEDITBOX_SetInputMode @004fdb00 into D2WinEditBox+0x26c (fpChangeCallback). Signature proven by RET 0x4 (1 stack arg, callee cleans) and MOV EAX,1.
// 1.14d mac: 002bbace
int __stdcall EditboxCallbackMainMenuEnterEmailCleanup(void * pUnknown) {
    EnterEmailCleanup();
    return 1;
}

// 1.14d mac: 002bbb4d
int __stdcall EnterEmailAddressPump(int nFrameIndex) {
    return 1;
}

// Edit-box change callback installed via D2WINEDITBOX_SetInputMode @004fdb00 into D2WinEditBox+0x26c (fpChangeCallback). Signature proven by RET 0x4 (1 stack arg, callee cleans) and MOV EAX,1.
// 1.14d mac: 002bbd8d
int __stdcall EditboxCallbackMainMenuShowDisconnectMessage(void * pUnknown) {
    ShowDisconnectMessage();
    return 1;
}

}} // namespace D2Launch::MainMenus

namespace D2Launch {

BOOL __stdcall UIMenuMainMenuAgainThunk(D2ControlStrc * pControl) {
    MainMenus::UIMenuMainMenuAgain();
    return 1;
}

} // namespace D2Launch

namespace D2Launch { namespace MainMenus {

// 1.14d mac: 002bbfc7
void __stdcall UIMenuYouWereDisconnectedFromBattleNet2() {
    BOOL bConnected = Launcher::gpBNetCallbacks->pfnIsSocketConnected();
    if (!bConnected) {
      uint16_t* pwszText;
      pwszText = D2Lang::StrTable::strtable::GetLocaleString(0x14e3);
      ShowPopupWithCancel(pwszText, UIMenuMainMenu);
      return;
    }

    Launcher::UIMenuMainMenuWithoutMenuButWithDiabloLogo();
    ::D2WinTextBox* pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x135);
    D2Win::Src::D2WinTextBox::SetText(pControl, D2Lang::StrTable::strtable::GetLocaleString(0x2b65), 0, false, 0);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x136);
    D2Win::Src::D2WinTextBox::SetText(pControl, D2Lang::StrTable::strtable::GetLocaleString(0x2b66), 0, false, 0);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x137);
    D2Win::Src::D2WinTextBox::SetText(pControl, D2Lang::StrTable::strtable::GetLocaleString(0x2b67), 0, false, 0);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x138);
    D2Win::Src::D2WinTextBox::SetText(pControl, D2Lang::StrTable::strtable::GetLocaleString(0x2b68), 0, false, 0);
    FormsCreateAnyFormFromListExEx(0x139);
    FormsCreateAnyFormFromListExEx(0x13a);
    FormsCreateAnyFormFromListExEx(0x13b);
    FormsCreateAnyFormFromListExEx(0x13c);
}

// 1.14d mac: 002bc13a
BOOL __stdcall OnPressChangePassword2(D2ControlMsg * pControlMsg) {
    UIMenuChangePassword();
    return 1;
}

// 1.14d mac: 002bc14f
BOOL __stdcall OnPressShowDisconnectedFromBattleNet(D2ControlMsg * pControlMsg) {
    UIMenuYouWereDisconnectedFromBattleNet();
    return 1;
}

// 1.14d mac: 002bc46e
BOOL __stdcall OnPressReturnToMainMenuAgainForBnetDisconnected2(D2ControlMsg * pControlMsg) {
    UIMenuMainMenuAgain();
    return 1;
}

// Edit-box change callback installed via D2WINEDITBOX_SetInputMode @004fdb00 into D2WinEditBox+0x26c (fpChangeCallback). Signature proven by RET 0x4 (1 stack arg, callee cleans) and MOV EAX,1.
// 1.14d mac: 002bc483
int __stdcall EditboxCallbackMainMenuShowDisconnectMessage2(void * pUnknown) {
    ShowDisconnectMessage2();
    return 1;
}

// 1.14d mac: 002bc7be
BOOL __stdcall OnPressShowDisconnectedFromBattleNet2ForBnetDisconnected3(D2ControlMsg * pControlMsg) {
    UIMenuYouWereDisconnectedFromBattleNet2();
    return 1;
}

// 1.14d mac: 002bb344
int __stdcall BnetConnectionPollCallback(int nFrameIndex) {
    BnetConnectionProgress();
    if (!ghBnetConnectHandle) {
      Launcher::ClearBusyFlag();
      ghBnetConnectHandle = Launcher::gpBNetCallbacks->pfnConnectToBattleNet();
      if (!ghBnetConnectHandle) {
        goto stop_message_loop;
      }
    }

    DWORD dwWaitResult;
    dwWaitResult = WaitForSingleObject(ghBnetConnectHandle, 0);
    if (!dwWaitResult) {
      D2Win::Src::D2WinMain::ClearMessageLoopFlag();
    }

    BOOL bBusy;
    bBusy = Launcher::GetBusyFlag();
    if (!bBusy) {
      return 1;
    }

    Launcher::gpBNetCallbacks->pfnDisconnect();
    stop_message_loop:
    D2Win::Src::D2WinMain::ClearMessageLoopFlag();
    return 1;
}

void __stdcall UIMenuConnectinToBattleNetWitProgressDots() {
    gbBNetConnectionProgressFlag = GetTickCount();
    FormsFreeList();
    SetGlobalFlag(1);
    D2ControlStrc* pBackgroundControl = FormsCreateAnyFormFromList(0xe2);
    D2Win::Src::D2WinMain::FormsSetGlobalFormImage(pBackgroundControl, 0);
    D2Win::Src::D2WinMain::SetUnsetFlag0x08(pBackgroundControl, 1);
    pBackgroundControl = FormsCreateAnyFormFromList(0xe3);
    D2Win::Src::D2WinMain::SetUnsetFlag0x08(pBackgroundControl, 1);
    ::D2WinTextBox* pTextBox = (::D2WinTextBox*)FormsCreateAnyFormFromList(0xe4);
    D2Win::Src::D2WinMain::SetUnsetFlag0x08((D2ControlStrc*)pTextBox, 1);
    D2Win::Src::D2WinTextBox::SetText(pTextBox, D2Lang::StrTable::strtable::GetLocaleString(0x1433), 0, false, 0);
    gpCtlBnetProgressBar = (::D2WinTextBox*)FormsCreateAnyFormFromList(0xe5);
    D2Win::Src::D2WinMain::SetUnsetFlag0x08((D2ControlStrc*)gpCtlBnetProgressBar, 1);
    gpCtlBnetProgressText = (::D2WinTextBox*)FormsCreateAnyFormFromList(0xe6);
    D2Win::Src::D2WinMain::SetUnsetFlag0x08((D2ControlStrc*)gpCtlBnetProgressText, 1);
    gbBnetProgressActive = -1;
    ghBnetConnectHandle = (HANDLE)0x0;
    SetGlobalValue1(Launcher::SetBusyFlag);
    BnetConnectionProgress();
}

// 1.14d mac: 002bbf9d
BOOL __stdcall OnPressShowDisconnectedFromBattleNet2ForBnetDisconnected(D2ControlMsg * pControlMsg) {
    UIMenuYouWereDisconnectedFromBattleNet2();
    return 1;
}

// 1.14d mac: 002bc164
BOOL __stdcall UIMenuYouWereDisconnectedFromBattleNet3Thunk(D2ControlMsg * pControlMsg) {
    UIMenuYouWereDisconnectedFromBattleNet3();
    return 1;
}

}} // namespace D2Launch::MainMenus
