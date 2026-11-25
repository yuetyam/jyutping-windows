#include "Private.h"
#include "Globals.h"
#include "Jyutping.h"
#include "CandidateListUIPresenter.h"
#include "CompositionProcessorEngine.h"
#include "EditSession.h"
#include "KeyHandlerEditSession.h"
#include "Compartment.h"
#include "Logger.h"
#include "PunctuationKey.h"
#include "VirtualInputKey.h"

// 0xF003, 0xF004 are the keys that the touch keyboard sends for next/previous
#define THIRDPARTY_NEXTPAGE  static_cast<WORD>(0xF003)
#define THIRDPARTY_PREVPAGE  static_cast<WORD>(0xF004)

namespace {

BOOL IsCapsLockOn()
{
    return (GetKeyState(VK_CAPITAL) & 0x0001) != 0;
}

class CInputMethodModeEditSession final : public CEditSessionBase
{
public:
    CInputMethodModeEditSession(_In_ CJyutping *pTextService, _In_ ITfContext *pContext,
        std::optional<InputMethodMode> targetMode = std::nullopt) :
        CEditSessionBase(pTextService, pContext),
        _targetMode(targetMode)
    {
    }

    STDMETHODIMP DoEditSession(TfEditCookie ec) override
    {
        HRESULT hr = _pTextService->_HandleCompositionFinalizeRaw(ec, _pContext);
        if (FAILED(hr))
        {
            return hr;
        }

        CCompositionProcessorEngine *pCompositionProcessorEngine = _pTextService->GetCompositionProcessorEngine();
        if (pCompositionProcessorEngine == nullptr)
        {
            return E_FAIL;
        }

        if (_targetMode.has_value())
        {
            return pCompositionProcessorEngine->SetInputMethodMode(*_targetMode);
        }

        return pCompositionProcessorEngine->ToggleInputMethodMode(
            _pTextService->_GetThreadMgr(),
            _pTextService->_GetClientId());
    }

private:
    std::optional<InputMethodMode> _targetMode;
};

// Commits the raw input of an open composition without touching the input method mode.
class CFinalizeCompositionEditSession final : public CEditSessionBase
{
public:
    CFinalizeCompositionEditSession(_In_ CJyutping *pTextService, _In_ ITfContext *pContext) :
        CEditSessionBase(pTextService, pContext)
    {
    }

    STDMETHODIMP DoEditSession(TfEditCookie ec) override
    {
        CCompositionProcessorEngine *pCompositionProcessorEngine = _pTextService->GetCompositionProcessorEngine();
        // The user may have switched back to Cantonese before this asynchronous session ran.
        if (pCompositionProcessorEngine == nullptr || pCompositionProcessorEngine->CurrentInputMethodMode() != InputMethodMode::ABC)
        {
            return S_OK;
        }
        return _pTextService->_HandleCompositionFinalizeRaw(ec, _pContext);
    }
};

BOOL IsPageNavigationFunction(KEYSTROKE_FUNCTION function)
{
    return function == FUNCTION_MOVE_PAGE_UP || function == FUNCTION_MOVE_PAGE_DOWN;
}

BOOL IsOptionsShortcut(UINT code)
{
    return code == VK_OEM_3 &&
        Global::CheckModifiers(Global::ModifiersValue, TF_MOD_CONTROL | TF_MOD_SHIFT);
}

} // namespace

// Because the code mostly works with VKeys, here map a WCHAR back to a VKKey for certain
// vkeys that the IME handles specially
__inline UINT VKeyFromVKPacketAndWchar(UINT vk, WCHAR wch)
{
    UINT vkRet = vk;
    if (LOWORD(vk) == VK_PACKET)
    {
        VirtualInputKey inputKey;
        if (VirtualInputKey::MatchInputKeyForCharacter(wch, &inputKey))
        {
            vkRet = inputKey.keyCode;
        }
        else if (wch == L' ')
        {
            vkRet = VK_SPACE;
        }
        else if (wch == L'-')
        {
            vkRet = VK_OEM_MINUS;
        }
        else if (wch == L'=')
        {
            vkRet = VK_OEM_PLUS;
        }
        else if (wch == L'[')
        {
            vkRet = VK_OEM_4;
        }
        else if (wch == L']')
        {
            vkRet = VK_OEM_6;
        }
        else if (wch == THIRDPARTY_NEXTPAGE)
        {
            vkRet = VK_NEXT;
        }
        else if (wch == THIRDPARTY_PREVPAGE)
        {
            vkRet = VK_PRIOR;
        }
    }
    return vkRet;
}

//+---------------------------------------------------------------------------
//
// _IsKeyEaten
//
//----------------------------------------------------------------------------

BOOL CJyutping::_IsKeyEaten(_In_ ITfContext *pContext, UINT codeIn, _Out_ UINT *pCodeOut, _Out_writes_(1) WCHAR *pwch, _Out_opt_ _KEYSTROKE_STATE *pKeyState)
{
    if (pCodeOut == nullptr)
    {
        return FALSE;
    }

    *pCodeOut = codeIn;

    // TSF can offer a key while focus/context teardown is in progress. Pass it through safely.
    if (pContext == nullptr || _pThreadMgr == nullptr || _pCompositionProcessorEngine == nullptr)
    {
        if (pKeyState)
        {
            pKeyState->Category = CATEGORY_NONE;
            pKeyState->Function = FUNCTION_NONE;
        }
        if (pwch)
        {
            *pwch = L'\0';
        }
        return FALSE;
    }

    BOOL isCantoneseMode = FALSE;
    CCompartment CompartmentKeyboardOpen(_pThreadMgr, _tfClientId, GUID_COMPARTMENT_KEYBOARD_OPENCLOSE);
    CompartmentKeyboardOpen._GetCompartmentBOOL(isCantoneseMode);

    BOOL isFullWidth = FALSE;
    CCompartment CompartmentCharacterForm(_pThreadMgr, _tfClientId, Global::JyutpingGuidCompartmentCharacterForm);
    CompartmentCharacterForm._GetCompartmentBOOL(isFullWidth);

    if (pKeyState)
    {
        pKeyState->Category = CATEGORY_NONE;
        pKeyState->Function = FUNCTION_NONE;
    }
    if (pwch)
    {
        *pwch = L'\0';
    }

    // if the keyboard is disabled, we don't eat keys.
    if (_IsKeyboardDisabled(pContext))
    {
        return FALSE;
    }

    // Caps Lock temporarily bypasses the IME. Finalize an open buffer before passing keys through,
    // including the Caps Lock key itself, without changing the selected input method mode.
    if (IsCapsLockOn() || codeIn == VK_CAPITAL)
    {
        if (pKeyState != nullptr && (_IsComposing() || _optionsMode))
        {
            pKeyState->Category = CATEGORY_INVOKE_COMPOSITION_EDIT_SESSION;
            pKeyState->Function = FUNCTION_FINALIZE_RAW_INPUT;
        }
        return FALSE;
    }

    //
    // Map virtual key to character code
    //
    BOOL isTouchKeyboardSpecialKeys = FALSE;
    WCHAR wch = ConvertVKey(codeIn);
    *pCodeOut = VKeyFromVKPacketAndWchar(codeIn, wch);
    if ((wch == THIRDPARTY_NEXTPAGE) || (wch == THIRDPARTY_PREVPAGE))
    {
        // We always eat the above softkeyboard special keys
        isTouchKeyboardSpecialKeys = TRUE;
        if (pwch)
        {
            *pwch = wch;
        }
    }

    if (IsOptionsShortcut(*pCodeOut))
    {
        return TRUE;
    }

    if (_optionsMode)
    {
        return TRUE;
    }

    // In ABC mode, don't eat keys, with the exception of touch keyboard special keys.
    if (!isCantoneseMode)
    {
        return isTouchKeyboardSpecialKeys;
    }

    if (pwch)
    {
        *pwch = wch;
    }

    //
    // Get composition engine
    //
    CCompositionProcessorEngine *pCompositionProcessorEngine;
    pCompositionProcessorEngine = _pCompositionProcessorEngine;

    BOOL isNoModifier = Global::CheckModifiers(Global::ModifiersValue, 0);
    BOOL isShifting = Global::CheckModifiers(Global::ModifiersValue, TF_MOD_SHIFT);
    const PunctuationKey* punctuationKey = (isNoModifier || isShifting) ? PunctuationKey::ForVirtualKey(*pCodeOut) : nullptr;
    BOOL shouldHandlePunctuation = punctuationKey != nullptr && punctuationKey->ShouldHandle(isShifting);
    BOOL isUnshiftedApostrophe = shouldHandlePunctuation && !isShifting &&
        punctuationKey->keyCode == VK_OEM_7;

    CANDIDATE_MODE candidateMode = _candidateMode;
#ifdef JYUTPING_IPC_TYPING_PROBE
    if (_pCandidateListUIPresenter && _pCandidateListUIPresenter->_AreCandidatesPending())
    {
        candidateMode = CANDIDATE_NONE;
    }
    if (isNoModifier && pContext == _pContext && candidateMode == CANDIDATE_NONE &&
        pCompositionProcessorEngine->IsIpcTypingRevision() &&
        (*pCodeOut == VK_SPACE || pCompositionProcessorEngine->IsIpcNumberSelection(*pCodeOut)))
    {
        if (pKeyState)
        {
            const bool isSpace = *pCodeOut == VK_SPACE;
            pKeyState->Category = isSpace ? CATEGORY_COMPOSING : CATEGORY_CANDIDATE;
            pKeyState->Function = isSpace ? FUNCTION_CONVERT : FUNCTION_SELECT_BY_NUMBER;
        }
        return TRUE;
    }
#endif

    if (isCantoneseMode)
    {
        //
        // The candidate or phrase list handles the keys through ITfKeyEventSink.
        //
        // eat only keys that CKeyHandlerEditSession can handles.
        //
        _KEYSTROKE_STATE evaluatedKeyState;
        _KEYSTROKE_STATE* pEvaluatedKeyState = pKeyState != nullptr ? pKeyState : &evaluatedKeyState;
        if (pCompositionProcessorEngine->IsVirtualKeyNeed(*pCodeOut, pwch, _IsComposing(), candidateMode, pEvaluatedKeyState))
        {
            BOOL isSyllableSeparator = isUnshiftedApostrophe &&
                pEvaluatedKeyState->Function == FUNCTION_INPUT;
            if (!shouldHandlePunctuation || isSyllableSeparator)
            {
                return TRUE;
            }
            if (!isShifting && IsPageNavigationFunction(pEvaluatedKeyState->Function))
            {
                return TRUE;
            }
        }
    }

    //
    // Punctuation
    //
    if (shouldHandlePunctuation)
    {
        if (pKeyState)
        {
            pKeyState->Category = CATEGORY_COMPOSING;
            pKeyState->Function = FUNCTION_PUNCTUATION_KEY;
        }
        return TRUE;
    }

    //
    // Character form
    //
    if (isFullWidth && pCompositionProcessorEngine->IsCharacterFormConvertible(wch))
    {
        if (candidateMode == CANDIDATE_NONE)
        {
            if (pKeyState)
            {
                pKeyState->Category = CATEGORY_COMPOSING;
                pKeyState->Function = FUNCTION_CHARACTER_FORM;
            }
            return TRUE;
        }
    }

    return isTouchKeyboardSpecialKeys;
}

//+---------------------------------------------------------------------------
//
// ConvertVKey
//
//----------------------------------------------------------------------------

WCHAR CJyutping::ConvertVKey(UINT code)
{
    //
    // Map virtual key to scan code
    //
    UINT scanCode = 0;
    scanCode = MapVirtualKey(code, 0);

    //
    // Keyboard state
    //
    BYTE abKbdState[256] = {'\0'};
    if (!GetKeyboardState(abKbdState))
    {
        return 0;
    }

    //
    // Map virtual key to character code
    //
    WCHAR wch = '\0';
    if (ToUnicode(code, scanCode, abKbdState, &wch, 1, 0) == 1)
    {
        return wch;
    }

    return 0;
}

//+---------------------------------------------------------------------------
//
// _IsKeyboardDisabled
//
//----------------------------------------------------------------------------

BOOL CJyutping::_IsKeyboardDisabled(_In_ ITfContext *pContext)
{
    if (pContext == nullptr)
    {
        return TRUE;
    }

    BOOL isDisabled = FALSE;
    CCompartment CompartmentKeyboardDisabled(pContext, _tfClientId, GUID_COMPARTMENT_KEYBOARD_DISABLED);
    CompartmentKeyboardDisabled._GetCompartmentBOOL(isDisabled);

    BOOL isEmptyContext = FALSE;
    CCompartment CompartmentEmptyContext(pContext, _tfClientId, GUID_COMPARTMENT_EMPTYCONTEXT);
    CompartmentEmptyContext._GetCompartmentBOOL(isEmptyContext);
    return isDisabled || isEmptyContext;
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnSetFocus
//
// Called by the system whenever this service gets the keystroke device focus.
//----------------------------------------------------------------------------

STDAPI CJyutping::OnSetFocus(BOOL fForeground)
{
	fForeground;

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnTestKeyDown
//
// Called by the system to query this service wants a potential keystroke.
//----------------------------------------------------------------------------

STDAPI CJyutping::OnTestKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten)
{
    if (pIsEaten == nullptr)
    {
        return E_INVALIDARG;
    }

    if (pContext == nullptr)
    {
        *pIsEaten = FALSE;
        return S_OK;
    }

    Global::UpdateModifiers(wParam, lParam);

    _KEYSTROKE_STATE KeystrokeState;
    WCHAR wch = '\0';
    UINT code = 0;
    *pIsEaten = _IsKeyEaten(pContext, (UINT)wParam, &code, &wch, &KeystrokeState);

    if (KeystrokeState.Category == CATEGORY_INVOKE_COMPOSITION_EDIT_SESSION)
    {
        //
        // Invoke key handler edit session
        //
        KeystrokeState.Category = CATEGORY_COMPOSING;

        _InvokeKeyHandler(pContext, code, wch, (DWORD)lParam, KeystrokeState);
    }

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnKeyDown
//
// Called by the system to offer this service a keystroke.  If *pIsEaten == TRUE
// on exit, the application will not handle the keystroke.
//----------------------------------------------------------------------------

STDAPI CJyutping::OnKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten)
{
    if (pIsEaten == nullptr)
    {
        return E_INVALIDARG;
    }

    if (pContext == nullptr)
    {
        *pIsEaten = FALSE;
        return S_OK;
    }

    Global::UpdateModifiers(wParam, lParam);

    _KEYSTROKE_STATE KeystrokeState;
    WCHAR wch = '\0';
    UINT code = 0;

    *pIsEaten = _IsKeyEaten(pContext, (UINT)wParam, &code, &wch, &KeystrokeState);

    if (*pIsEaten)
    {
        if (IsOptionsShortcut(code))
        {
            *pIsEaten = SUCCEEDED(ToggleOptionsMode(pContext));
            return S_OK;
        }
        if (_optionsMode)
        {
            *pIsEaten = _HandleOptionsKey(pContext, code);
            return S_OK;
        }

        bool needInvokeKeyHandler = true;
        //
        // Invoke key handler edit session
        //
        if (code == VK_ESCAPE)
        {
            KeystrokeState.Category = CATEGORY_COMPOSING;
        }

        // Always eat THIRDPARTY_NEXTPAGE and THIRDPARTY_PREVPAGE keys, but don't always process them.
        if ((wch == THIRDPARTY_NEXTPAGE) || (wch == THIRDPARTY_PREVPAGE))
        {
            needInvokeKeyHandler = !((KeystrokeState.Category == CATEGORY_NONE) && (KeystrokeState.Function == FUNCTION_NONE));
        }

        if (needInvokeKeyHandler)
        {
            _InvokeKeyHandler(pContext, code, wch, (DWORD)lParam, KeystrokeState);
        }
    }
    else if (KeystrokeState.Category == CATEGORY_INVOKE_COMPOSITION_EDIT_SESSION)
    {
        // Invoke key handler edit session
        KeystrokeState.Category = CATEGORY_COMPOSING;
        _InvokeKeyHandler(pContext, code, wch, (DWORD)lParam, KeystrokeState);
    }

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnTestKeyUp
//
// Called by the system to query this service wants a potential keystroke.
//----------------------------------------------------------------------------

STDAPI CJyutping::OnTestKeyUp(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten)
{
    if (pIsEaten == nullptr)
    {
        return E_INVALIDARG;
    }

    if (pContext == nullptr)
    {
        *pIsEaten = FALSE;
        return S_OK;
    }

    Global::UpdateModifiers(wParam, lParam);

    WCHAR wch = '\0';
    UINT code = 0;

    *pIsEaten = _IsKeyEaten(pContext, (UINT)wParam, &code, &wch, NULL);

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnKeyUp
//
// Called by the system to offer this service a keystroke.  If *pIsEaten == TRUE
// on exit, the application will not handle the keystroke.
//----------------------------------------------------------------------------

STDAPI CJyutping::OnKeyUp(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten)
{
    if (pIsEaten == nullptr)
    {
        return E_INVALIDARG;
    }

    if (pContext == nullptr)
    {
        *pIsEaten = FALSE;
        return S_OK;
    }

    Global::UpdateModifiers(wParam, lParam);

    WCHAR wch = '\0';
    UINT code = 0;

    *pIsEaten = _IsKeyEaten(pContext, (UINT)wParam, &code, &wch, NULL);

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnPreservedKey
//
// Called when a hotkey (registered by us, or by the system) is typed.
//----------------------------------------------------------------------------

STDAPI CJyutping::OnPreservedKey(ITfContext *pContext, REFGUID rguid, BOOL *pIsEaten)
{
    if (pIsEaten == nullptr)
    {
        return E_INVALIDARG;
    }

    if (IsCapsLockOn() || _pCompositionProcessorEngine == nullptr || _pThreadMgr == nullptr)
    {
        *pIsEaten = FALSE;
        return S_OK;
    }

    CCompositionProcessorEngine *pCompositionProcessorEngine;
    pCompositionProcessorEngine = _pCompositionProcessorEngine;

    // Switching the input mode while composing must finalize the composition
    // inside an edit session, for the Shift toggle key and the preserved keys
    // that set a different mode alike.
    std::optional<InputMethodMode> preservedKeyInputMethodMode = pCompositionProcessorEngine->InputMethodModeForPreservedKey(rguid);
    BOOL needsCompositionFinalize = pCompositionProcessorEngine->ShouldHandleInputMethodModePreservedKey(rguid) ||
        (preservedKeyInputMethodMode.has_value() &&
            *preservedKeyInputMethodMode != pCompositionProcessorEngine->CurrentInputMethodMode());
    if (pContext != nullptr && _IsComposing() && needsCompositionFinalize)
    {
        CInputMethodModeEditSession *pEditSession = new (std::nothrow) CInputMethodModeEditSession(this, pContext, preservedKeyInputMethodMode);
        if (pEditSession == nullptr)
        {
            *pIsEaten = FALSE;
            return S_OK;
        }

        HRESULT editSessionResult = E_FAIL;
        HRESULT requestResult = pContext->RequestEditSession(
            _tfClientId,
            pEditSession,
            TF_ES_ASYNCDONTCARE | TF_ES_READWRITE,
            &editSessionResult);
        pEditSession->Release();

        *pIsEaten = SUCCEEDED(requestResult) &&
            (editSessionResult == TF_S_ASYNC || SUCCEEDED(editSessionResult));
        if (!*pIsEaten)
        {
            Global::Log(
                L"InputMethodMode edit session failed: requestHr=0x%08X editSessionHr=0x%08X",
                static_cast<unsigned int>(requestResult),
                static_cast<unsigned int>(editSessionResult));
        }
        return S_OK;
    }

    BOOL isCharacterVariantPreservedKey = pCompositionProcessorEngine->IsCharacterVariantPreservedKey(rguid);
    pCompositionProcessorEngine->OnPreservedKey(rguid, pIsEaten, _GetThreadMgr(), _GetClientId());

    if (*pIsEaten && isCharacterVariantPreservedKey && _pCandidateListUIPresenter)
    {
        RefreshCandidateListAfterCharacterVariantChange();
    }

    return S_OK;
}

void CJyutping::RefreshCandidateListAfterCharacterVariantChange()
{
    if (!_pCompositionProcessorEngine || _candidateMode == CANDIDATE_PUNCTUATION)
    {
        return;
    }
    if (!_pCandidateListUIPresenter)
    {
#if defined(JYUTPING_BACKEND_RPC) && defined(JYUTPING_IPC_TYPING_PROBE)
        if (_IsComposing() && _pContext)
        {
            _pCompositionProcessorEngine->PrepareIpcSuggestions();
        }
#endif
        return;
    }

    UINT selectedCandidateIndex = 0;
    _pCandidateListUIPresenter->GetSelection(&selectedCandidateIndex);

    CJyutpingArray<CCandidateListItem> candidateList;
    _pCompositionProcessorEngine->GetCandidateList(&candidateList);
    if (candidateList.Count() > 0)
    {
        _pCandidateListUIPresenter->_SetText(&candidateList);
        _pCandidateListUIPresenter->_SetSelection(static_cast<int>(selectedCandidateIndex));
    }
}

void CJyutping::RefreshCandidateWindowFontSizes()
{
    if (_pCandidateListUIPresenter)
    {
        _pCandidateListUIPresenter->_UpdateFontSizes();
    }
}

// Updates the checked rows of an open options view, for example after another client app changed a setting.
void CJyutping::RefreshOptionsView()
{
    if (!_optionsMode || _pCandidateListUIPresenter == nullptr)
    {
        return;
    }

    COptionsView::Row rows[10] = {};
    _BuildOptionsRows(rows);
    _pCandidateListUIPresenter->_RefreshOptions(rows);
}

void CJyutping::FinalizeCompositionForABCMode()
{
    if (_pContext == nullptr || !_IsComposing())
    {
        return;
    }

    // Commit the raw input, the same as switching to ABC mode in this client app. The edit session runs
    // asynchronously, because this is called from compartment change notifications.
    CFinalizeCompositionEditSession *pEditSession = new (std::nothrow) CFinalizeCompositionEditSession(this, _pContext);
    if (pEditSession == nullptr)
    {
        return;
    }

    HRESULT editSessionResult = E_FAIL;
    HRESULT requestResult = _pContext->RequestEditSession(_tfClientId, pEditSession, TF_ES_ASYNC | TF_ES_READWRITE, &editSessionResult);
    pEditSession->Release();
    if (FAILED(requestResult))
    {
        Global::Log(L"FinalizeCompositionForABCMode: RequestEditSession failed: hr=0x%08X", static_cast<unsigned int>(requestResult));
    }
}

//+---------------------------------------------------------------------------
//
// _InitKeyEventSink
//
// Advise a keystroke sink.
//----------------------------------------------------------------------------

BOOL CJyutping::_InitKeyEventSink()
{
    ITfKeystrokeMgr* pKeystrokeMgr = nullptr;
    HRESULT hr = S_OK;

    if (FAILED(_pThreadMgr->QueryInterface(IID_ITfKeystrokeMgr, (void **)&pKeystrokeMgr)))
    {
        return FALSE;
    }

    hr = pKeystrokeMgr->AdviseKeyEventSink(_tfClientId, (ITfKeyEventSink *)this, TRUE);

    pKeystrokeMgr->Release();

    return (hr == S_OK);
}

//+---------------------------------------------------------------------------
//
// _UninitKeyEventSink
//
// Unadvise a keystroke sink.  Assumes we have advised one already.
//----------------------------------------------------------------------------

void CJyutping::_UninitKeyEventSink()
{
    ITfKeystrokeMgr* pKeystrokeMgr = nullptr;

    if (FAILED(_pThreadMgr->QueryInterface(IID_ITfKeystrokeMgr, (void **)&pKeystrokeMgr)))
    {
        return;
    }

    pKeystrokeMgr->UnadviseKeyEventSink(_tfClientId);

    pKeystrokeMgr->Release();
}
