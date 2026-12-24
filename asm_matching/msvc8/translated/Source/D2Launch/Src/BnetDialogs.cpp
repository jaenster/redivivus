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

static D2ControlStrc * gpCtlBnetProgressBar2 = 0; D2_STATIC_GUARD(gpCtlBnetProgressBar2, "gpCtlBnetProgressBar2");
static ::D2WinTextBox * gpCtlBnetProgressBar = 0; D2_STATIC_GUARD(gpCtlBnetProgressBar, "gpCtlBnetProgressBar");
static ::D2WinTextBox * gpCtlBnetProgressText = 0; D2_STATIC_GUARD(gpCtlBnetProgressText, "gpCtlBnetProgressText");
static int gbBnetProgressActive = 0; D2_STATIC_GUARD(gbBnetProgressActive, "gbBnetProgressActive");
static HANDLE ghBnetConnectHandle = 0; D2_STATIC_GUARD(ghBnetConnectHandle, "ghBnetConnectHandle");
static unsigned int gbBNetConnectionProgressFlag = {0}; D2_STATIC_GUARD(gbBNetConnectionProgressFlag, "gbBNetConnectionProgressFlag");
static ::D2WinEditBox * gpCharSelAccountNameInputControl = 0; D2_STATIC_GUARD(gpCharSelAccountNameInputControl, "gpCharSelAccountNameInputControl");
static ::D2WinEditBox * gpCtlDisconnectMessage1 = 0; D2_STATIC_GUARD(gpCtlDisconnectMessage1, "gpCtlDisconnectMessage1");
static ::D2WinEditBox * gpCtlDisconnectMessage2 = 0; D2_STATIC_GUARD(gpCtlDisconnectMessage2, "gpCtlDisconnectMessage2");
static ::D2WinEditBox * gpCtlDisconnectMessage3 = 0; D2_STATIC_GUARD(gpCtlDisconnectMessage3, "gpCtlDisconnectMessage3");
static ::D2WinEditBox * gpnEmailBuffer = 0; D2_STATIC_GUARD(gpnEmailBuffer, "gpnEmailBuffer");
static ::D2WinEditBox * gpCtlEnterEmailInput = 0; D2_STATIC_GUARD(gpCtlEnterEmailInput, "gpCtlEnterEmailInput");
static D2ControlStrc * gpCtlEmailConfirmButton = 0; D2_STATIC_GUARD(gpCtlEmailConfirmButton, "gpCtlEmailConfirmButton");
static uint32_t gbEmailAddressScreenReady = 0; D2_STATIC_GUARD(gbEmailAddressScreenReady, "gbEmailAddressScreenReady");
static ::D2WinEditBox * gpCharSelPasswordInputControl = 0; D2_STATIC_GUARD(gpCharSelPasswordInputControl, "gpCharSelPasswordInputControl");
static ::D2WinEditBox * gpCtlDisconnectDialog = 0; D2_STATIC_GUARD(gpCtlDisconnectDialog, "gpCtlDisconnectDialog");
static D2ControlStrc * gpCtlBnetPasswordOkButton = 0; D2_STATIC_GUARD(gpCtlBnetPasswordOkButton, "gpCtlBnetPasswordOkButton");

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

    Launcher::gptComInt->pfnGetConnectionState(&nConnectionState);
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
      D2Win::Src::D2WinTextBox::SetText(gpCtlBnetProgressBar, D2Lang::StrTable::strtable::StrGetStringByIndex((uint16_t)gbBnetProgressActive), 0, false, 0);
    }

    DWORD dwTickCount = GetTickCount();
    sprintf(szDots, "%.*s", (int)((dwTickCount - gbBNetConnectionProgressFlag) / 0xfa % 0x14) + 1, "....................");
    D2Win::Src::D2WinTextBox::ClearAllLines(gpCtlBnetProgressText);
    D2Win::Src::D2WinTextBox::SetTextFromAnsiSimple(gpCtlBnetProgressText, szDots);
}

// 1.14d mac: 002bb7fc
static BOOL sIsValidEmailAddress(char * szText) {
    uint32_t nTextLen;
    if (!szText) {
      return 0;
    }

    BOOL bIsValidEmail = 0;
    char* pszAtSign = Storm::Source::SSTR::SStrChr(szText, '@');
    if (pszAtSign) {
      char* pszDot;
      pszDot = Storm::Source::SSTR::SStrChr(pszAtSign, '.');
      if (pszDot && pszAtSign > szText && pszDot > pszAtSign + 1) {
        nTextLen = Storm::Source::SSTR::SStrLen(szText);
        if ((int)nTextLen > (int)(pszDot - szText + 1)) {
          bIsValidEmail = 1;
        }
      }
    }

    return bIsValidEmail;
}

}} // namespace D2Launch::MainMenus

namespace D2Launch {

BOOL __stdcall MainMenuOnPressSkipEmailAddress(D2ControlStrc * pControl) {
    Launcher::gptComInt->pfnSendSetEmail("");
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
    CreateMessageBox(nullptr, D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b5e), 0x2b61, 0x13ef, pfnOnPress1, pfnOnPress2, bEnableHotkeys, bSingleButtonEscape);
    return 1;
}

// 1.14d mac: 002bb8fb
BOOL __stdcall OnPressAcceptEmailAddress(D2ControlMsg * pControlMsg) {
    gbEmailAddressScreenReady = 1;
    D2Win::Src::D2WinMain::ClearMessageLoopFlag();
    return 1;
}

// 1.14d mac: 002bbae3
void __stdcall EnterEmailCleanup() {
    uint16_t* wszEmail = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpnEmailBuffer->sControl);
    uint16_t* wszEmailConfirm = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCtlEnterEmailInput->sControl);
    BOOL bVisible = D2Lang::Unicode::UNISYS::strlen(wszEmail) > 0;
    bVisible |= D2Lang::Unicode::UNISYS::strlen(wszEmailConfirm) > 0;
    D2Win::Src::D2WinMain::SetControlVisible(gpCtlEmailConfirmButton, bVisible);
}

// Edit-box change callback installed via D2WINEDITBOX_SetInputMode @004fdb00 into D2WinEditBox+0x26c (fpChangeCallback). Signature proven by RET 0x4 (1 stack arg, callee cleans) and MOV EAX,1.
// 1.14d mac: 002bbace
int __stdcall EditboxCallbackMainMenuEnterEmailCleanup(void * pUnknown) {
    EnterEmailCleanup();
    return 1;
}

// 1.14d mac: 002bb91d
void __stdcall UIMenuEnterEmailAddress() {
    gbEmailAddressScreenReady = 0;
    Launcher::UIMenuMainMenuWithoutMenuButWithDiabloLogo();
    ::D2WinTextBox* pTextBox = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x122);
    D2Win::Src::D2WinTextBox::SetText(pTextBox, D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b55), 0, false, 0);
    pTextBox = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x123);
    D2Win::Src::D2WinTextBox::SetText(pTextBox, D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b56), 0, false, 0);
    FormsCreateAnyFormFromListExEx(0x120);
    pTextBox = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x124);
    uint16_t* wszLabel = D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b57);
    D2Win::Src::D2WinImage::SetTextW(pTextBox, wszLabel);
    gpnEmailBuffer = (::D2WinEditBox*)FormsCreateAnyFormFromListExEx(0x126);
    D2Win::Src::D2WinEditBox::SetChangeCallback(gpnEmailBuffer, EditboxCallbackMainMenuEnterEmailCleanup);
    FormsCreateAnyFormFromListExEx(0x121);
    pTextBox = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x125);
    wszLabel = D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b58);
    D2Win::Src::D2WinImage::SetTextW(pTextBox, wszLabel);
    gpCtlEnterEmailInput = (::D2WinEditBox*)FormsCreateAnyFormFromListExEx(0x127);
    D2Win::Src::D2WinEditBox::SetChangeCallback(gpCtlEnterEmailInput, EditboxCallbackMainMenuEnterEmailCleanup);
    gpCtlEmailConfirmButton = FormsCreateAnyFormFromListExEx(0x128);
    FormsCreateAnyFormFromListExEx(0x129);
    FormsCreateAnyFormFromListExEx(0x12a);
    D2Win::Src::D2WinMain::SetFocusedControl(&gpnEmailBuffer->sControl);
    D2Win::Src::D2WinEditBox::LinkTabOrder(gpnEmailBuffer, gpCtlEnterEmailInput);
    D2Win::Src::D2WinEditBox::LinkTabOrder(gpCtlEnterEmailInput, gpnEmailBuffer);
    EnterEmailCleanup();
}

// 1.14d mac: 002bbb4d
int __stdcall EnterEmailAddressPump(int nFrameIndex) {
    return 1;
}

// 1.14d mac: 002bbb57
BOOL __stdcall EnterEmailCallback() {
    return gbEmailAddressScreenReady;
}

// 1.14d mac: 002bbda2
void __stdcall ShowDisconnectMessage() {
    uint16_t* pwszText = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCharSelPasswordInputControl->sControl);
    BOOL bEnableOk = D2Lang::Unicode::UNISYS::strlen(pwszText) > 0;
    if (bEnableOk) {
      char szPassword[256];
      pwszText = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCtlDisconnectDialog->sControl);
      D2Lang::WideCharToUTF8(szPassword, (const UnicodeChar*)pwszText, 0x100);
      bEnableOk = sIsValidEmailAddress(szPassword);
    }

    D2Win::Src::D2WinMain::SetControlVisible(gpCtlBnetPasswordOkButton, bEnableOk);
}

// Edit-box change callback installed via D2WINEDITBOX_SetInputMode @004fdb00 into D2WinEditBox+0x26c (fpChangeCallback). Signature proven by RET 0x4 (1 stack arg, callee cleans) and MOV EAX,1.
// 1.14d mac: 002bbd8d
int __stdcall EditboxCallbackMainMenuShowDisconnectMessage(void * pUnknown) {
    ShowDisconnectMessage();
    return 1;
}

// 1.14d mac: 002bbb69
void __stdcall UIMenuYouWereDisconnectedFromBattleNet() {
    uint16_t* pwszText;
    BOOL bConnected = Launcher::gptComInt->pfnIsSocketConnected();
    if (!bConnected) {
      pwszText = D2Lang::StrTable::strtable::StrGetStringByIndex(0x14e3);
      ShowPopupWithCancel(pwszText, UIMenuMainMenu);
      return;
    }

    Launcher::UIMenuMainMenuWithoutMenuButWithDiabloLogo();
    ::D2WinTextBox* pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(299);
    D2Win::Src::D2WinTextBox::SetText(pControl, D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b6a), 0, false, 0);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x12e);
    D2Win::Src::D2WinTextBox::SetText(pControl, D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b5f), 0, false, 0);
    FormsCreateAnyFormFromListExEx(0x12f);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x130);
    pwszText = D2Lang::StrTable::strtable::StrGetStringByIndex(0x1468);
    D2Win::Src::D2WinImage::SetTextW(pControl, pwszText);
    gpCharSelPasswordInputControl = (::D2WinEditBox*)FormsCreateAnyFormFromListExEx(0x131);
    D2Win::Src::D2WinEditBox::SetMaxLength(gpCharSelPasswordInputControl, 0x10);
    D2Win::Src::D2WinEditBox::SetFilterCallback(gpCharSelPasswordInputControl, EditBoxFilterCheckCharNameForBnetDisconnect);
    D2Win::Src::D2WinEditBox::SetChangeCallback(gpCharSelPasswordInputControl, EditboxCallbackMainMenuShowDisconnectMessage);
    FormsCreateAnyFormFromListExEx(0x132);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x133);
    pwszText = D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b57);
    D2Win::Src::D2WinImage::SetTextW(pControl, pwszText);
    gpCtlDisconnectDialog = (::D2WinEditBox*)FormsCreateAnyFormFromListExEx(0x134);
    D2Win::Src::D2WinEditBox::SetChangeCallback(gpCtlDisconnectDialog, EditboxCallbackMainMenuShowDisconnectMessage);
    D2Win::Src::D2WinEditBox::SetTextFromAnsi(gpCharSelPasswordInputControl, gptParams->szLastBnetAccount);
    D2Win::Src::D2WinMain::SetFocusedControl(&gpCharSelPasswordInputControl->sControl);
    D2Win::Src::D2WinEditBox::LinkTabOrder(gpCharSelPasswordInputControl, gpCtlDisconnectDialog);
    D2Win::Src::D2WinEditBox::LinkTabOrder(gpCtlDisconnectDialog, gpCharSelPasswordInputControl);
    gpCtlBnetPasswordOkButton = FormsCreateAnyFormFromListExEx(300);
    FormsCreateAnyFormFromListExEx(0x12d);
    ShowDisconnectMessage();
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
    BOOL bConnected = Launcher::gptComInt->pfnIsSocketConnected();
    if (!bConnected) {
      uint16_t* pwszText;
      pwszText = D2Lang::StrTable::strtable::StrGetStringByIndex(0x14e3);
      ShowPopupWithCancel(pwszText, UIMenuMainMenu);
      return;
    }

    Launcher::UIMenuMainMenuWithoutMenuButWithDiabloLogo();
    ::D2WinTextBox* pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x135);
    D2Win::Src::D2WinTextBox::SetText(pControl, D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b65), 0, false, 0);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x136);
    D2Win::Src::D2WinTextBox::SetText(pControl, D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b66), 0, false, 0);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x137);
    D2Win::Src::D2WinTextBox::SetText(pControl, D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b67), 0, false, 0);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x138);
    D2Win::Src::D2WinTextBox::SetText(pControl, D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b68), 0, false, 0);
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

// 1.14d mac: 002bc498
void __stdcall ShowDisconnectMessage2() {
    char szField1[256];
    char szField3[256];
    char szField2[256];
    uint16_t* pwszText = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCharSelAccountNameInputControl->sControl);
    BOOL bVisible = D2Lang::Unicode::UNISYS::strlen(pwszText) > 2;
    if (bVisible) {
      pwszText = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCtlDisconnectMessage1->sControl);
      D2Lang::WideCharToUTF8(szField1, (const UnicodeChar*)pwszText, 0x100);
      bVisible = sIsValidEmailAddress(szField1);
      if (bVisible) {
        pwszText = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCtlDisconnectMessage3->sControl);
        D2Lang::WideCharToUTF8(szField3, (const UnicodeChar*)pwszText, 0x100);
        bVisible = sIsValidEmailAddress(szField3);
        if (bVisible) {
          pwszText = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCtlDisconnectMessage2->sControl);
          D2Lang::WideCharToUTF8(szField2, (const UnicodeChar*)pwszText, 0x100);
          bVisible = sIsValidEmailAddress(szField2);
        }
      }
    }

    D2Win::Src::D2WinMain::SetControlVisible(gpCtlBnetProgressBar2, bVisible);
}

// Edit-box change callback installed via D2WINEDITBOX_SetInputMode @004fdb00 into D2WinEditBox+0x26c (fpChangeCallback). Signature proven by RET 0x4 (1 stack arg, callee cleans) and MOV EAX,1.
// 1.14d mac: 002bc483
int __stdcall EditboxCallbackMainMenuShowDisconnectMessage2(void * pUnknown) {
    ShowDisconnectMessage2();
    return 1;
}

// 1.14d mac: 002bc179
void __stdcall UIMenuYouWereDisconnectedFromBattleNet3() {
    uint16_t* pwszText;
    BOOL bConnected = Launcher::gptComInt->pfnIsSocketConnected();
    if (!bConnected) {
      pwszText = D2Lang::StrTable::strtable::StrGetStringByIndex(0x14e3);
      ShowPopupWithCancel(pwszText, UIMenuMainMenu);
      return;
    }

    Launcher::UIMenuMainMenuWithoutMenuButWithDiabloLogo();
    ::D2WinTextBox* pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x13d);
    D2Win::Src::D2WinTextBox::SetText(pControl, D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b6c), 0, false, 0);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x13e);
    D2Win::Src::D2WinTextBox::SetText(pControl, D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b70), 0, false, 0);
    FormsCreateAnyFormFromListExEx(0x13f);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x140);
    pwszText = D2Lang::StrTable::strtable::StrGetStringByIndex(0x1468);
    D2Win::Src::D2WinImage::SetTextW(pControl, pwszText);
    gpCharSelAccountNameInputControl = (::D2WinEditBox*)FormsCreateAnyFormFromListExEx(0x141);
    D2Win::Src::D2WinEditBox::SetTextFromAnsi(gpCharSelAccountNameInputControl, gptParams->szLastBnetAccount);
    D2Win::Src::D2WinEditBox::SetMaxLength(gpCharSelAccountNameInputControl, 0x10);
    D2Win::Src::D2WinEditBox::SetFilterCallback(gpCharSelAccountNameInputControl, EditBoxFilterCheckCharNameForBnetDisconnect);
    D2Win::Src::D2WinEditBox::SetChangeCallback(gpCharSelAccountNameInputControl, EditboxCallbackMainMenuShowDisconnectMessage2);
    FormsCreateAnyFormFromListExEx(0x142);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x143);
    pwszText = D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b6d);
    D2Win::Src::D2WinImage::SetTextW(pControl, pwszText);
    gpCtlDisconnectMessage1 = (::D2WinEditBox*)FormsCreateAnyFormFromListExEx(0x144);
    D2Win::Src::D2WinEditBox::SetChangeCallback(gpCtlDisconnectMessage1, EditboxCallbackMainMenuShowDisconnectMessage2);
    FormsCreateAnyFormFromListExEx(0x145);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x146);
    pwszText = D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b6e);
    D2Win::Src::D2WinImage::SetTextW(pControl, pwszText);
    gpCtlDisconnectMessage3 = (::D2WinEditBox*)FormsCreateAnyFormFromListExEx(0x147);
    D2Win::Src::D2WinEditBox::SetChangeCallback(gpCtlDisconnectMessage3, EditboxCallbackMainMenuShowDisconnectMessage2);
    FormsCreateAnyFormFromListExEx(0x148);
    pControl = (::D2WinTextBox*)FormsCreateAnyFormFromListExEx(0x149);
    pwszText = D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b6f);
    D2Win::Src::D2WinImage::SetTextW(pControl, pwszText);
    gpCtlDisconnectMessage2 = (::D2WinEditBox*)FormsCreateAnyFormFromListExEx(0x14a);
    D2Win::Src::D2WinEditBox::SetChangeCallback(gpCtlDisconnectMessage2, EditboxCallbackMainMenuShowDisconnectMessage2);
    gpCtlBnetProgressBar2 = FormsCreateAnyFormFromListExEx(0x14b);
    FormsCreateAnyFormFromListExEx(0x14c);
    D2Win::Src::D2WinMain::SetFocusedControl(&gpCharSelAccountNameInputControl->sControl);
    D2Win::Src::D2WinEditBox::LinkTabOrder(gpCharSelAccountNameInputControl, gpCtlDisconnectMessage1);
    D2Win::Src::D2WinEditBox::LinkTabOrder(gpCtlDisconnectMessage1, gpCtlDisconnectMessage3);
    D2Win::Src::D2WinEditBox::LinkTabOrder(gpCtlDisconnectMessage3, gpCtlDisconnectMessage2);
    D2Win::Src::D2WinEditBox::LinkTabOrder(gpCtlDisconnectMessage2, gpCharSelAccountNameInputControl);
    ShowDisconnectMessage2();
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
      ghBnetConnectHandle = Launcher::gptComInt->pfnConnectToBattleNet();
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

    Launcher::gptComInt->pfnDisconnect();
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
    D2Win::Src::D2WinTextBox::SetText(pTextBox, D2Lang::StrTable::strtable::StrGetStringByIndex(0x1433), 0, false, 0);
    gpCtlBnetProgressBar = (::D2WinTextBox*)FormsCreateAnyFormFromList(0xe5);
    D2Win::Src::D2WinMain::SetUnsetFlag0x08((D2ControlStrc*)gpCtlBnetProgressBar, 1);
    gpCtlBnetProgressText = (::D2WinTextBox*)FormsCreateAnyFormFromList(0xe6);
    D2Win::Src::D2WinMain::SetUnsetFlag0x08((D2ControlStrc*)gpCtlBnetProgressText, 1);
    gbBnetProgressActive = -1;
    ghBnetConnectHandle = (HANDLE)0x0;
    SetGlobalValue1(Launcher::SetBusyFlag);
    BnetConnectionProgress();
}

// pfnOnPress1 at Stack[-0x118] is declared OnPress * although the decompiler reports it
// "should be unmapped": MSVC spills DismissPopup there and then folds the value,
// so the slot has one and only one stored value and that value is an OnPress. Without a
// declared variable the slot surfaces as an untyped pointer and renders as code *, which no
// OnPress parameter will accept. Do not delete it to silence the warning.
// 1.14d mac: 002bb6b2
BOOL __stdcall OnPressSubmitEmailAddress(D2ControlMsg * pControlMsg) {
    char szEmail[256];
    OnPress pfnOnPress1;
    int32_t nMsgBoxArg5;
    int32_t nMsgBoxArg7;
    int32_t nMsgBoxArg8;
    BOOL bEmailValid;
    uint16_t* pwszEmail1 = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpnEmailBuffer->sControl);
    uint16_t* pwszEmail2 = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCtlEnterEmailInput->sControl);
    int32_t nEmailCmp = D2Lang::Unicode::UNISYS::StringCompareWideStrings(pwszEmail1, pwszEmail2);
    if (!nEmailCmp) {
      D2Lang::WideCharToUTF8(szEmail, (const UnicodeChar*)pwszEmail1, 0x100);
      bEmailValid = sIsValidEmailAddress(szEmail);
      if (!bEmailValid) {
        OnPress pfnBtn1Press;
        nMsgBoxArg5 = 1;
        nEmailCmp = 0x13ee;
        pfnBtn1Press = (OnPress)DismissPopup;
        CreateMessageBox(D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b5c), D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b5d), nEmailCmp, 0, pfnBtn1Press, nullptr, nMsgBoxArg5, 0);
        return 1;
      }

      Launcher::gptComInt->pfnSendSetEmail(szEmail);
      D2Win::Src::D2WinMain::ClearMessageLoopFlag();
      return 1;
    }

    nMsgBoxArg8 = 0;
    nMsgBoxArg7 = 1;
    pfnOnPress1 = (OnPress)DismissPopup;
    CreateMessageBox(nullptr, D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b5b), 0x13ee, 0, pfnOnPress1, nullptr, nMsgBoxArg7, nMsgBoxArg8);
    return 1;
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

// 1.14d mac: 002bc5a9
BOOL __stdcall HandleEmailChange(D2ControlStrc * pControl) {
    uint16_t* pwszOldEmail;
    uint16_t* pwszNewEmail1;
    uint16_t* pwszNewEmail2;
    int32_t nEmailCmp;
    BOOL bResult;
    uint16_t nStrId;
    uint16_t aBuffer[256];
    char szNewEmail1[256];
    char szAccount[256];
    char szOldEmail[256];
    OnPress pfnBtn1Press;
    int32_t nMsgBoxArg5;
    int32_t nMsgBoxArg7;
    int32_t nMsgBoxArg8;
    OnPress pfnBtn2Press;
    if (!pControl) {
      UIMenuYouWereDisconnectedFromBattleNet2();
    } else {
      uint16_t* pwszAccount;
      bResult = D2Win::Src::D2WinMain::GetControlVisible(gpCtlBnetProgressBar2);
      if (bResult) {
        pwszAccount = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCharSelAccountNameInputControl->sControl);
        pwszOldEmail = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCtlDisconnectMessage1->sControl);
        pwszNewEmail1 = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCtlDisconnectMessage3->sControl);
        pwszNewEmail2 = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCtlDisconnectMessage2->sControl);
        nEmailCmp = D2Lang::Unicode::UNISYS::StringCompareWideStrings(pwszNewEmail1, pwszNewEmail2);
        if (!nEmailCmp) {
          nEmailCmp = D2Lang::Unicode::UNISYS::StringCompareWideStrings(pwszOldEmail, pwszNewEmail1);
          if (nEmailCmp) {
            D2Lang::WideCharToUTF8(szAccount, (const UnicodeChar*)pwszAccount, 0x100);
            D2Lang::WideCharToUTF8(szOldEmail, (const UnicodeChar*)pwszOldEmail, 0x100);
            D2Lang::WideCharToUTF8(szNewEmail1, (const UnicodeChar*)pwszNewEmail1, 0x100);
            D2Lang::WideCharToUTF8((char*)(aBuffer + 0x80), (const UnicodeChar*)pwszNewEmail1, 0x100);
            bResult = Launcher::gptComInt->pfnIsSocketConnected();
            if (bResult) {
              bResult = Launcher::gptComInt->pfnSendChangeEmail(szAccount, szOldEmail, szNewEmail1);
              if (bResult) {
                UIMenuMainMenuAgain();
                return 1;
              }
            }

            pwszAccount = D2Lang::StrTable::strtable::StrGetStringByIndex(0x14e3);
            ShowPopupWithCancel(pwszAccount, UIMenuMainMenu);
            return 0;
          }

          Fog::File::CONTAINER_InitializeBuffer(aBuffer, 2, 0x100, D2Lang::Unicode::UNISYS::StringZeroOneWCHAR);
          nStrId = 0x2b71;
        } else {
          Fog::File::CONTAINER_InitializeBuffer(aBuffer, 2, 0x100, D2Lang::Unicode::UNISYS::StringZeroOneWCHAR);
          nStrId = 0x2b72;
        }

        nMsgBoxArg8 = 0;
        nMsgBoxArg7 = 1;
        pfnBtn2Press = 0;
        nMsgBoxArg5 = 0;
        nEmailCmp = 0x13ee;
        pfnBtn1Press = (OnPress)DismissPopup;
        CreateMessageBox(nullptr, D2Lang::StrTable::strtable::StrGetStringByIndex(nStrId), nEmailCmp, nMsgBoxArg5, pfnBtn1Press, pfnBtn2Press, nMsgBoxArg7, nMsgBoxArg8);
        return 1;
      }
    }

    return 1;
}

// 1.14d mac: 002bbe39
BOOL __stdcall OnSubmitResetPassword(D2ControlStrc * pControl) {
    uint16_t* pwszPassword;
    BOOL bResult;
    char szAccount[256];
    char szPassword[256];
    OnPress pfnBtn1Press;
    int32_t nMsgBoxArg5;
    int32_t nMsgBoxArg7;
    int32_t nMsgBoxArg8;
    int32_t nMsgBoxTitleId;
    OnPress pfnBtn2Press;
    if (!pControl) {
      UIMenuYouWereDisconnectedFromBattleNet2();
    } else {
      uint16_t* pwszAccount;
      bResult = D2Win::Src::D2WinMain::GetControlVisible(gpCtlBnetPasswordOkButton);
      if (bResult) {
        pwszAccount = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCharSelPasswordInputControl->sControl);
        pwszPassword = D2Win::Src::D2WinEditBox::FormsTextInputGetValue(&gpCtlDisconnectDialog->sControl);
        D2Lang::WideCharToUTF8(szAccount, (const UnicodeChar*)pwszAccount, 0x100);
        D2Lang::WideCharToUTF8(szPassword, (const UnicodeChar*)pwszPassword, 0x100);
        bResult = Launcher::gptComInt->pfnIsSocketConnected();
        if (bResult) {
          bResult = Launcher::gptComInt->pfnSendResetPassword(szAccount, szPassword);
          if (bResult) {
            nMsgBoxArg8 = 0;
            nMsgBoxArg7 = 1;
            pfnBtn2Press = 0;
            nMsgBoxArg5 = 0;
            nMsgBoxTitleId = 0x13ee;
            pfnBtn1Press = (OnPress)UIMenuMainMenuAgainThunk;
            CreateMessageBox(nullptr, D2Lang::StrTable::strtable::StrGetStringByIndex(0x2b60), nMsgBoxTitleId, nMsgBoxArg5, pfnBtn1Press, pfnBtn2Press, nMsgBoxArg7, nMsgBoxArg8);
            return 1;
          }
        }

        pwszAccount = D2Lang::StrTable::strtable::StrGetStringByIndex(0x14e3);
        ShowPopupWithCancel(pwszAccount, UIMenuMainMenu);
        return 0;
      }
    }

    return 1;
}

}} // namespace D2Launch::MainMenus
