/*MIT License
* 
* Copyright (c) 2026-2027 Joud Kandeel
* 
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to deal
* in the Software without restriction, including without limitation the rights
* to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
* copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
* 
* The above copyright notice and this permission notice shall be included in all
* copies or substantial portions of the Software.
* 
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
* OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
* SOFTWARE.
*
*/

#include "4J_Input.h"
#include <stdint.h>
#include <SDL3/SDL.h>
#include <memory>

#define MAX_JOYPADS 4
#define MAX_SWAP_SLOTS 2
#define MAX_SWAP_ENTRIES 4

#define INVALID_UINT64 (uint64_t)(~0);
#define INVALID_UINT32 (uint32_t)(~0);
#define INVALID_UINT16 (uint16_t)(~0);
#define INVALID_UINT8 (uint8_t)(~0);

#if defined(_WIN32) || defined(_WIN64)
extern "C" __declspec(dllimport) int __stdcall QueryPerformanceCounter(size_t* freq);
#endif

class pImpl {
public:
	struct InputState {
		bool bConnected;
		bool bButtons[SDL_GAMEPAD_BUTTON_COUNT];
		int16_t n16Axis[SDL_GAMEPAD_AXIS_COUNT];

		// @CDevJoud: for better cpu caching
		char padding[24];
	};

	struct JoyPad {
		bool bIsDisabled;
		bool bIsConnected;
		bool bWasConnected;
		bool bHasConnected;

		uint32_t uButtons;
		uint32_t uOldButtons;
		int32_t nButtonsPressed;
		int32_t nButtonsReleased;

		int32_t nRightThumbX;
		int32_t nRightThumbY;
		int32_t nLeftThumbX;
		int32_t nLeftThumbY;

		uint32_t uNormalizedRightThumbX;
		uint32_t uNormalizedRightThumbY;
		uint32_t uNormalizedLeftThumbX;
		uint32_t uNormalizedLeftThumbY;

		float fNormalizedRightThumbX;
		float fNormalizedRightThumbY;
		float fNormalizedLeftThumbX;
		float fNormalizedLeftThumbY;

		uint8_t u8LeftTriggerState;
		uint8_t u8RightTriggerState;

		// @todo: might be changed later
		float* pfLeftThumbXAxisMap;
		float* pfLeftThumbYAxisMap;
		float* pfRightThumbXAxisMap;
		float* pfRightThumbYAxisMap;

		float fSensitivity;

		uint8_t* pu8LeftTriggerAxisMap;
		uint8_t* pu8RightTriggerAxisMap;

		uint8_t u8MappingValue;
		uint8_t u8InputStateIndex;
		InputState* pInputStates;
		//std::unique_ptr<InputState> pInputStates;
		SDL_Gamepad* pGamepad;
		SDL_Joystick* pJoystick;
	};

	struct TimeInfo {
		uint64_t n64StartTime;
		uint64_t n64TotalHoldTicks;
		float fTotalHoldTime;
		float fLastRepeatTime;
		bool bInitialPressHandled;
	};

	pImpl() {
		memset(this->bIsMenuDisplayed, 0, 4);

		this->InitTime();

		this->fRepeatDelaySecs = 0.5f;
		this->fRepeatRateSecs = 0.8f;
		this->szDebugSequenceName = nullptr;
		this->uDebugSequenceIndex = 0;
		this->pDebugSequenceFn = nullptr;

		memset(this->bSwapEnabled, 0, sizeof(this->bSwapEnabled));
		memset(this->nSwapEntryCount, 0, sizeof(this->nSwapEntryCount));
		memset(this->SwapTable, 0, sizeof(this->SwapTable));
	}

	void Initialize(
		int32_t nInputState,
		uint8_t u8Map,
		uint8_t u8Action,
		uint8_t u8MenuAction
	) {
		SDL_assert(nInputState > 0);
		SDL_assert(u8Map > 0);
		SDL_assert(u8Action > 0);

		memset(this->JoyPads, 0, sizeof(this->JoyPads));

		this->u8InputState = static_cast<uint8_t>(nInputState);

		//Some magic numbers that i have no idea what it means
		this->nDeadzone = 0x2710;
		this->nMovementRangeMax = 0x7FFF;

		this->nEffectiveRange = this->nMovementRangeMax - this->nDeadzone;
		this->fEffectiveRange = static_cast<float>(this->nEffectiveRange);
		//originaly it divides with 2 but we can optimize it by right bit shifting
		this->nHalfRange = this->nEffectiveRange >> 1;

		if (!this->bSDLInitialized) {

			bool ret = SDL_Init(SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK | SDL_INIT_EVENTS);
			if (ret != 0) {
				SDL_Log("SDL input init failed: %s", SDL_GetError());
			}
			this->bSDLInitialized = ret;
		}

		for (int32_t i = 0; i < MAX_JOYPADS; i++) {
			this->JoyPads[i].pInputStates			= new InputState[this->u8InputState];
			this->JoyPads[i].u8InputStateIndex		= 0;
			this->JoyPads[i].pGamepad				= nullptr;
			this->JoyPads[i].pJoystick				= nullptr;
			this->JoyPads[i].pfLeftThumbXAxisMap    = &this->JoyPads[i].fNormalizedLeftThumbX;
			this->JoyPads[i].pfLeftThumbYAxisMap    = &this->JoyPads[i].fNormalizedLeftThumbY;
			this->JoyPads[i].pfRightThumbXAxisMap   = &this->JoyPads[i].fNormalizedRightThumbX;
			this->JoyPads[i].pfRightThumbYAxisMap   = &this->JoyPads[i].fNormalizedRightThumbY;
			this->JoyPads[i].pu8LeftTriggerAxisMap  = &this->JoyPads[i].u8LeftTriggerState;
			this->JoyPads[i].pu8RightTriggerAxisMap = &this->JoyPads[i].u8RightTriggerState;
			this->JoyPads[i].fSensitivity			= 1.0f;
		}

		this->JoypadMap = (unsigned int**)operator new[](u8Map * sizeof(int*));
		for (int i = 0; i < u8Map; i++) {
			JoypadMap[i] = (unsigned int*)operator new[](u8Action * sizeof(int));
		}

		//One dimensional array better than ptr tables
		//this->JoypadMap = new uint32_t[u8Map * u8Action];

		this->u8JoypadMap = u8Map;
		this->u8JoypadMapAction = u8Action;
		this->u8MenuAction = u8MenuAction;
		this->bJoypadMapArrayIsSetup = false;


	}

	void InitTime(void) {
		size_t ticksPerSec = 0;
		QueryPerformanceCounter(&ticksPerSec);

		this->fTickToSeconds = 1.0f / static_cast<float>(ticksPerSec);

		memset(this->n64LastActivityTime, 0, sizeof(this->n64LastActivityTime));
	}

	void Tick(void) {
		this->UpdateJoypads();
	}

	void UpdateJoypads(void) {
		SDL_assert(this->bJoypadMapArrayIsSetup);

		SDL_PumpEvents();

		for (int32_t i = 0; i < MAX_JOYPADS; i++) {
			auto& thisPad = JoyPads[i];

			thisPad.uOldButtons = thisPad.uButtons;
			thisPad.uButtons = thisPad.nRightThumbX = thisPad.nRightThumbY = thisPad.nLeftThumbX = thisPad.nLeftThumbY = thisPad.u8LeftTriggerState = thisPad.u8RightTriggerState = 0;
		}
		
		for (int32_t i = 0; i < MAX_JOYPADS; i++) {
			if (!this->JoyPads[i].bIsDisabled) {
				auto& thisPad = JoyPads[i];

				bool bOldIsConnected = thisPad.bIsConnected;
				thisPad.u8InputStateIndex = (thisPad.u8InputStateIndex + 1) % this->u8InputState;

				bool bIsConnected = false;
				if (thisPad.pGamepad != nullptr) {
					bIsConnected = SDL_GamepadConnected(thisPad.pGamepad);
					if (!bIsConnected) {
						SDL_CloseGamepad(thisPad.pGamepad);
						thisPad.pGamepad = nullptr;
					}
				}

				if (!bIsConnected && thisPad.pJoystick != nullptr) {
					bIsConnected = SDL_JoystickConnected(thisPad.pJoystick);
					if (!bIsConnected) {
						SDL_CloseJoystick(thisPad.pJoystick);
						thisPad.pJoystick = nullptr;
					}
				}

				if (!bIsConnected) {
					OpenPadDevice(thisPad, i);
					if (thisPad.pGamepad != nullptr) {
						bIsConnected = SDL_GamepadConnected(thisPad.pGamepad);
					}
					else if (thisPad.pJoystick != nullptr) {
						bIsConnected = SDL_JoystickConnected(thisPad.pJoystick);
					}
				}

				thisPad.bIsConnected = bIsConnected;

				bool bWasConnected = bOldIsConnected && !thisPad.bIsConnected;
				thisPad.bWasConnected = bWasConnected;

				bool bHasConnected = !bOldIsConnected && thisPad.bIsConnected;
				thisPad.bHasConnected = bHasConnected;

				if (thisPad.bIsConnected) {
					SetJoypadValues(thisPad);

					thisPad.nButtonsPressed = ~thisPad.uOldButtons & thisPad.uButtons;
					thisPad.nButtonsReleased = ~thisPad.uButtons & thisPad.uOldButtons;

					for (int bit = 0; bit < 24; ++bit) {
						if ((thisPad.nButtonsPressed & (1 << bit)) != 0) {
							GetStartTime(i, bit);
						}
						else if ((thisPad.uButtons & (1 << bit)) != 0) {
							UpdateTime(i, bit);
						}
					}
				}
				else if (thisPad.bWasConnected) {
					ClearJoypadValues(thisPad);
				}

				if (this->pDebugSequenceFn && (thisPad.nButtonsPressed & (_360_JOY_BUTTON_A | _360_JOY_BUTTON_B | _360_JOY_BUTTON_X | _360_JOY_BUTTON_Y |
					_360_JOY_BUTTON_RB | _360_JOY_BUTTON_LB)) != 0) {
					char chSeq = 0;

					if ((thisPad.nButtonsPressed & _360_JOY_BUTTON_A) == _360_JOY_BUTTON_A) {
						chSeq = 'A';
					}
					else if ((thisPad.nButtonsPressed & _360_JOY_BUTTON_B) == _360_JOY_BUTTON_B) {
						chSeq = 'B';
					}
					else if ((thisPad.nButtonsPressed & _360_JOY_BUTTON_X) == _360_JOY_BUTTON_X) {
						chSeq = 'X';
					}
					else if ((thisPad.nButtonsPressed & _360_JOY_BUTTON_Y) == _360_JOY_BUTTON_Y) {
						chSeq = 'Y';
					}
					else if ((thisPad.nButtonsPressed & _360_JOY_BUTTON_LB) == _360_JOY_BUTTON_LB) {
						chSeq = 'L';
					}
					else if ((thisPad.nButtonsPressed & _360_JOY_BUTTON_RB) == _360_JOY_BUTTON_RB) {
						chSeq = 'R';
					}

					if (this->szDebugSequenceName[this->uDebugSequenceIndex] == chSeq) {
						if (!this->szDebugSequenceName[this->uDebugSequenceIndex++]) {
							this->uDebugSequenceIndex = 0;
							(this->pDebugSequenceFn)(this->pDebugSequenceParam);
						}
					}
					else {
						this->uDebugSequenceIndex = 0;
					}
				}
			}
		}
	}

	void OpenPadDevice(JoyPad& pad, int32_t padIndex) {
		if (pad.pGamepad != nullptr || pad.pJoystick != nullptr) {
			return;
		}

		if (padIndex >= 0 && padIndex < MAX_JOYPADS) {
			if (this->nPadScanCounters[padIndex] != 0) {
				this->nPadScanCounters[padIndex]--;
				return;
			}
			this->nPadScanCounters[padIndex] = this->kPadScanIntervalTicks;
		}

		int gamepadCount = 0;
		SDL_JoystickID* gamepads = SDL_GetGamepads(&gamepadCount);

		if (gamepadCount > padIndex) {
			pad.pGamepad = SDL_OpenGamepad(gamepads[padIndex]);
		}
		SDL_free(gamepads);

		if (pad.pGamepad != nullptr)
			return;

		int joystickCount = 0;
		SDL_JoystickID* joysticks = SDL_GetJoysticks(&joystickCount);

		if (joystickCount > padIndex) {
			pad.pJoystick = SDL_OpenJoystick(joysticks[padIndex]);
		}
		SDL_free(joysticks);
	}

	void SetJoypadValues(JoyPad& pThisPad) {

		const auto ToTriggerValue = [](int16_t axis) -> uint8_t {
			if (axis <= 0)
				return 0;
			if (axis >= 32767)
				return 0xFF;
			return static_cast<uint8_t>(axis >> 7);
			};

		auto& pState = pThisPad.pInputStates[pThisPad.u8InputStateIndex];

		if (!pThisPad.pGamepad) {
			pState.bConnected = false;
			return;
		}

		pState.bConnected = true;
		if (pThisPad.pGamepad != nullptr) {
			pState.bButtons[SDL_GAMEPAD_BUTTON_SOUTH]			= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_SOUTH) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_EAST]			= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_EAST) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_WEST]			= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_WEST) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_NORTH]			= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_NORTH) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_START]			= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_START) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_BACK]			= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_BACK) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER]	= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER]	= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_LEFT_STICK]		= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_LEFT_STICK) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_RIGHT_STICK]		= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_RIGHT_STICK) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_DPAD_UP]			= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_DPAD_UP) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_DPAD_DOWN]		= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_DPAD_LEFT]		= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_DPAD_LEFT) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_DPAD_RIGHT]		= SDL_GetGamepadButton(pThisPad.pGamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) != 0;
			
			pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTX]				= SDL_GetGamepadAxis(pThisPad.pGamepad, SDL_GAMEPAD_AXIS_LEFTX);
			pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTY]				= SDL_GetGamepadAxis(pThisPad.pGamepad, SDL_GAMEPAD_AXIS_LEFTY);
			pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTX]				= SDL_GetGamepadAxis(pThisPad.pGamepad, SDL_GAMEPAD_AXIS_RIGHTX);
			pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTY]				= SDL_GetGamepadAxis(pThisPad.pGamepad, SDL_GAMEPAD_AXIS_RIGHTY);
			pState.n16Axis[SDL_GAMEPAD_AXIS_LEFT_TRIGGER]		= SDL_GetGamepadAxis(pThisPad.pGamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
			pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER]		= SDL_GetGamepadAxis(pThisPad.pGamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
		}
		else if (pThisPad.pJoystick != nullptr) {
			pState.bButtons[SDL_GAMEPAD_BUTTON_SOUTH]			= SDL_GetJoystickButton(pThisPad.pJoystick, 3); // saw
			pState.bButtons[SDL_GAMEPAD_BUTTON_EAST]			= SDL_GetJoystickButton(pThisPad.pJoystick, 1);
			pState.bButtons[SDL_GAMEPAD_BUTTON_WEST]			= SDL_GetJoystickButton(pThisPad.pJoystick, 2);
			pState.bButtons[SDL_GAMEPAD_BUTTON_NORTH]			= SDL_GetJoystickButton(pThisPad.pJoystick, 0);
			pState.bButtons[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER]	= SDL_GetJoystickButton(pThisPad.pJoystick, 4);
			pState.bButtons[SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER]	= SDL_GetJoystickButton(pThisPad.pJoystick, 5);
			pState.bButtons[SDL_GAMEPAD_BUTTON_BACK]			= SDL_GetJoystickButton(pThisPad.pJoystick, 6);
			pState.bButtons[SDL_GAMEPAD_BUTTON_START]			= SDL_GetJoystickButton(pThisPad.pJoystick, 7);
			pState.bButtons[SDL_GAMEPAD_BUTTON_LEFT_STICK]		= SDL_GetJoystickButton(pThisPad.pJoystick, 8);
			pState.bButtons[SDL_GAMEPAD_BUTTON_RIGHT_STICK]		= SDL_GetJoystickButton(pThisPad.pJoystick, 9);

			Uint8 hatState = SDL_GetJoystickHat(pThisPad.pJoystick, 0);
			pState.bButtons[SDL_GAMEPAD_BUTTON_DPAD_UP]			= (hatState & SDL_HAT_UP) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_DPAD_DOWN]		= (hatState & SDL_HAT_DOWN) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_DPAD_LEFT]		= (hatState & SDL_HAT_LEFT) != 0;
			pState.bButtons[SDL_GAMEPAD_BUTTON_DPAD_RIGHT]		= (hatState & SDL_HAT_RIGHT) != 0;

			pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTX]				= SDL_GetJoystickAxis(pThisPad.pJoystick, 0);
			pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTY]				= SDL_GetJoystickAxis(pThisPad.pJoystick, 1);
			pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTX]				= SDL_GetJoystickAxis(pThisPad.pJoystick, 2);
			pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTY]				= SDL_GetJoystickAxis(pThisPad.pJoystick, 3);
			pState.n16Axis[SDL_GAMEPAD_AXIS_LEFT_TRIGGER]		= SDL_GetJoystickAxis(pThisPad.pJoystick, 4);
			pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER]		= SDL_GetJoystickAxis(pThisPad.pJoystick, 5);
		}
		else {
			for (int button = 0; button < SDL_GAMEPAD_BUTTON_COUNT; ++button)
				pState.bButtons[button] = false;
			for (int axis = 0; axis < SDL_GAMEPAD_AXIS_COUNT; ++axis)
				pState.n16Axis[axis] = 0;
		}
		
		if (pState.n16Axis[SDL_GAMEPAD_AXIS_LEFT_TRIGGER] > 0x7Fu) {
			pThisPad.uButtons |= _360_JOY_BUTTON_LT;
		}
		if (pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER] > 0x7Fu) {
			pThisPad.uButtons |= _360_JOY_BUTTON_RT;
		}

		if (pState.bButtons[SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_RB;
		}
		if (pState.bButtons[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_LB;
		}

		if (pState.bButtons[SDL_GAMEPAD_BUTTON_SOUTH]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_A;
		}
		if (pState.bButtons[SDL_GAMEPAD_BUTTON_EAST]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_B;
		}

		if (pState.bButtons[SDL_GAMEPAD_BUTTON_WEST]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_X;
		}
		if (pState.bButtons[SDL_GAMEPAD_BUTTON_NORTH]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_Y;
		}

		if (pState.bButtons[SDL_GAMEPAD_BUTTON_START]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_START;
		}
		if (pState.bButtons[SDL_GAMEPAD_BUTTON_BACK]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_BACK;
		}

		if (pState.bButtons[SDL_GAMEPAD_BUTTON_LEFT_STICK]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_LTHUMB;
		}
		if (pState.bButtons[SDL_GAMEPAD_BUTTON_RIGHT_STICK]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_RTHUMB;
		}

		if (pState.bButtons[SDL_GAMEPAD_BUTTON_DPAD_UP]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_DPAD_UP;
		}
		if (pState.bButtons[SDL_GAMEPAD_BUTTON_DPAD_DOWN]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_DPAD_DOWN;
		}
		if (pState.bButtons[SDL_GAMEPAD_BUTTON_DPAD_LEFT]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_DPAD_LEFT;
		}
		if (pState.bButtons[SDL_GAMEPAD_BUTTON_DPAD_RIGHT]) {
			pThisPad.uButtons |= _360_JOY_BUTTON_DPAD_RIGHT;
		}

		if (pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTX] > this->nHalfRange + this->nDeadzone) {
			pThisPad.uButtons |= _360_JOY_BUTTON_LSTICK_RIGHT;
		}
		if (pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTX] < -this->nDeadzone - this->nHalfRange) {
			pThisPad.uButtons |= _360_JOY_BUTTON_LSTICK_LEFT;
		}

		if (pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTY] < -this->nDeadzone - this->nHalfRange) {
			pThisPad.uButtons |= _360_JOY_BUTTON_RSTICK_UP; // flipped
		}
		if (pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTY] > this->nHalfRange + this->nDeadzone) {
			pThisPad.uButtons |= _360_JOY_BUTTON_RSTICK_DOWN; // flipped
		}
		if (pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTX] > this->nHalfRange + this->nDeadzone) {
			pThisPad.uButtons |= _360_JOY_BUTTON_RSTICK_RIGHT;
		}
		if (pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTX] < -this->nDeadzone - this->nHalfRange) {
			pThisPad.uButtons |= _360_JOY_BUTTON_RSTICK_LEFT;
		}

		if (pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTY] < -this->nDeadzone - this->nHalfRange) {
			pThisPad.uButtons |= _360_JOY_BUTTON_LSTICK_UP; // flipped
		}
		if (pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTY] > this->nHalfRange + this->nDeadzone) {
			pThisPad.uButtons |= _360_JOY_BUTTON_LSTICK_DOWN; // flipped
		}

		pThisPad.u8LeftTriggerState  = ToTriggerValue(pState.n16Axis[SDL_GAMEPAD_AXIS_LEFT_TRIGGER]);
		pThisPad.u8RightTriggerState = ToTriggerValue(pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER]);

		if (pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTX] <= this->nDeadzone) {
			if (pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTX] >= -this->nDeadzone)
				pThisPad.nRightThumbX = 0;
			else
				pThisPad.nRightThumbX = this->nDeadzone + pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTX];
		}
		else {
			pThisPad.nRightThumbX = pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTX] - this->nDeadzone;
		}
		if (pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTY] <= this->nDeadzone) {
			if (pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTY] >= -this->nDeadzone)
				pThisPad.nRightThumbY = 0;
			else
				pThisPad.nRightThumbY = this->nDeadzone + pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTY];
		}
		else {
			pThisPad.nRightThumbY = pState.n16Axis[SDL_GAMEPAD_AXIS_RIGHTY] - this->nDeadzone;
		}
		if (pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTX] <= this->nDeadzone) {
			if (pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTX] >= -this->nDeadzone)
				pThisPad.nLeftThumbX = 0;
			else
				pThisPad.nLeftThumbX = this->nDeadzone + pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTX];
		}
		else {
			pThisPad.nLeftThumbX = pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTX] - this->nDeadzone;
		}
		if (pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTY] <= this->nDeadzone) {
			if (pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTY] >= -this->nDeadzone)
				pThisPad.nLeftThumbY = 0;
			else
				pThisPad.nLeftThumbY = this->nDeadzone + pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTY];
		}
		else {
			pThisPad.nLeftThumbY = pState.n16Axis[SDL_GAMEPAD_AXIS_LEFTY] - this->nDeadzone;
		}

		pThisPad.uNormalizedLeftThumbX  =   pThisPad.nLeftThumbX  / this->nEffectiveRange;
		pThisPad.uNormalizedLeftThumbY  = -(pThisPad.nLeftThumbY  / this->nEffectiveRange); // flipped
		pThisPad.uNormalizedRightThumbX =   pThisPad.nRightThumbX / this->nEffectiveRange;
		pThisPad.uNormalizedRightThumbY = -(pThisPad.nRightThumbY / this->nEffectiveRange); // flipped

		pThisPad.fNormalizedLeftThumbX  =   pThisPad.nLeftThumbX  / this->fEffectiveRange;
		pThisPad.fNormalizedLeftThumbY  = -(pThisPad.nLeftThumbY  / this->fEffectiveRange); // flipped
		pThisPad.fNormalizedRightThumbX =   pThisPad.nRightThumbX / this->fEffectiveRange;
		pThisPad.fNormalizedRightThumbY = -(pThisPad.nRightThumbY / this->fEffectiveRange); // flipped
	}

	void GetStartTime(int32_t iPad, int32_t iKey) {


		QueryPerformanceCounter(&this->Timers[iPad][iKey].n64StartTime);

		this->Timers[iPad][iKey].n64TotalHoldTicks = 0;
		this->Timers[iPad][iKey].fTotalHoldTime = 0;
		this->Timers[iPad][iKey].fLastRepeatTime = 0;
		this->Timers[iPad][iKey].bInitialPressHandled = false;

		this->n64LastActivityTime[iPad] = this->Timers[iPad][iKey].n64StartTime;
	}

	void UpdateTime(int32_t iPad, int32_t iKey) {
		size_t qwDeltaTime;
		QueryPerformanceCounter(&qwDeltaTime);

		uint64_t qwNewTime = qwDeltaTime - this->Timers[iPad][iKey].n64StartTime;
		this->Timers[iPad][iKey].n64TotalHoldTicks+= qwNewTime;

		this->Timers[iPad][iKey].n64StartTime = qwDeltaTime;
		this->Timers[iPad][iKey].fTotalHoldTime = this->Timers[iPad][iKey].fTotalHoldTime + (this->fTickToSeconds * qwNewTime);

		this->n64LastActivityTime[iPad] = this->Timers[iPad][iKey].n64StartTime;
	}

	void ClearJoypadValues(JoyPad& pThisPad) {
		pThisPad.nButtonsPressed = pThisPad.nButtonsReleased = pThisPad.uButtons = pThisPad.u8LeftTriggerState = pThisPad.u8RightTriggerState = pThisPad.nRightThumbX = pThisPad.nRightThumbY = pThisPad.nLeftThumbX = pThisPad.nLeftThumbY = pThisPad.uNormalizedLeftThumbX = pThisPad.uNormalizedLeftThumbY = pThisPad.uNormalizedRightThumbX = pThisPad.uNormalizedRightThumbY = pThisPad.fNormalizedLeftThumbX = pThisPad.fNormalizedLeftThumbY = pThisPad.fNormalizedRightThumbX = pThisPad.fNormalizedRightThumbY = 0;
	}

	void SetDeadzoneAndMovementRange(uint32_t deadzone, uint32_t movementRange) {
		this->nDeadzone = deadzone;
		this->nMovementRangeMax = movementRange;
		this->nEffectiveRange = this->nMovementRangeMax - this->nDeadzone;
		this->nHalfRange = this->nEffectiveRange >> 1;
	}

	void SetGameJoypadMaps(uint8_t n8Map, uint8_t n8Action, uint32_t nActionVal) {
		SDL_assert(n8Map < this->u8JoypadMap);
		SDL_assert(n8Action < this->u8JoypadMapAction);

		this->JoypadMap[n8Map][n8Action] = nActionVal;
	}

	uint32_t GetGameJoypadMaps(uint8_t n8Map, uint8_t n8Action) {
		SDL_assert(n8Map < this->u8JoypadMap);
		SDL_assert(n8Action < this->u8JoypadMapAction);

		unsigned int uiVal = this->JoypadMap[n8Map][n8Action];
		return ApplyButtonSwap(0, uiVal);
	}

	uint32_t ApplyButtonSwap(int32_t iPad, uint32_t iInput) const {
		if (iPad < 0 || iPad >= MAX_JOYPADS) return iInput;

		for (int32_t iSlot = 0; iSlot < MAX_SWAP_SLOTS; iSlot++) {
			if (!this->bSwapEnabled[iPad][iSlot]) continue;

			for (int iEntry = 0; iEntry < this->nSwapEntryCount[iPad][iSlot]; iEntry++) {
				auto btnFrom = this->SwapTable[iPad][iSlot][iEntry].btnFrom;
				auto btnTo = this->SwapTable[iPad][iSlot][iEntry].btnTo;

				if (iInput & btnFrom) {
					iInput = (iInput & ~btnFrom) | btnTo;
				}
				else if (iInput & btnTo) {
					iInput = (iInput & ~btnTo) | btnFrom;
				}
			}
		}
		return iInput;
	}

	void SetJoypadSensitivity(int32_t iPad, float fSensitivity) {
		this->JoyPads[iPad].fSensitivity = fSensitivity;
	}

	uint32_t GetGameJoypadMapsRaw(uint8_t u8Map, uint8_t u8Action) {
		SDL_assert(u8Map < this->u8JoypadMap);
		SDL_assert(u8Action < this->u8JoypadMapAction);

		return this->JoypadMap[u8Map][u8Action];
	}

	void SetJoypadMapValue(int32_t iPad, uint8_t u8Map) {
		this->bJoypadMapArrayIsSetup = true;
		this->JoyPads[iPad].u8MappingValue = u8Map;
	}

	uint8_t GetJoypadMapValue(int32_t iPad) const {
		if (iPad >= 0 && iPad <= MAX_JOYPADS) {
			return this->JoyPads[iPad].u8MappingValue;
		}
		return 0;
	}

	void SetJoypadStickAxisMap(int32_t iPad, uint32_t uiFrom, uint32_t uiTo) {
		float* pfTo = nullptr;

		switch (uiTo) {
		case AXIS_MAP_LX: pfTo = &this->JoyPads[iPad].fNormalizedLeftThumbX; break;
		case AXIS_MAP_LY: pfTo = &this->JoyPads[iPad].fNormalizedLeftThumbY; break;
		case AXIS_MAP_RX: pfTo = &this->JoyPads[iPad].fNormalizedRightThumbX; break;
		case AXIS_MAP_RY: pfTo = &this->JoyPads[iPad].fNormalizedRightThumbY; break;
		}

		switch (uiFrom) {
		case AXIS_MAP_LX: this->JoyPads[iPad].pfLeftThumbXAxisMap = pfTo; break;
		case AXIS_MAP_LY: this->JoyPads[iPad].pfLeftThumbYAxisMap = pfTo; break;
		case AXIS_MAP_RX: this->JoyPads[iPad].pfRightThumbXAxisMap = pfTo; break;
		case AXIS_MAP_RY: this->JoyPads[iPad].pfRightThumbYAxisMap = pfTo; break;
		}
	}

	void SetJoypadStickTriggerMap(int32_t iPad, uint32_t uiFrom, uint32_t uiTo) {
		uint8_t* pucTo = nullptr;

		switch (uiTo) {
		case TRIGGER_MAP_0: pucTo = &this->JoyPads[iPad].u8RightTriggerState; break;
		case TRIGGER_MAP_1: pucTo = &this->JoyPads[iPad].u8LeftTriggerState; break;
		}

		switch (uiFrom) {
		case TRIGGER_MAP_0: this->JoyPads[iPad].pu8RightTriggerAxisMap = pucTo; break;
		case TRIGGER_MAP_1: this->JoyPads[iPad].pu8LeftTriggerAxisMap = pucTo; break;
		}
	}

	bool IsPadConnected(int32_t iPad) {
		return this->JoyPads[iPad].bIsConnected;
	}

	uint32_t GetValue(int32_t iPad, uint8_t u8Action, bool bRepeat = false) {
		if (this->bIsMenuDisplayed[iPad] && u8Action > this->u8MenuAction) {
			return 0;
		}

		unsigned char ucMap = this->JoyPads[iPad].u8MappingValue;
		unsigned int uiMapping = this->JoypadMap[ucMap][u8Action];

		if (u8Action > this->u8MenuAction)
			uiMapping = ApplyButtonSwap(iPad, uiMapping);

		unsigned int uiVal = uiMapping & this->JoyPads[iPad].uButtons;
		if (!uiVal || !bRepeat) {
			return uiVal;
		}

		int iKeyVal = 0;
		for (int iKey = this->JoypadMap[ucMap][u8Action]; (iKey & 1) == 0; iKey >>= 1) {
			iKeyVal++;
		}

		if (this->fRepeatDelaySecs <= this->Timers[iPad][iKeyVal].fTotalHoldTime || this->Timers[iPad][iKeyVal].bInitialPressHandled) {
			if (this->Timers[iPad][iKeyVal].fTotalHoldTime < this->fRepeatDelaySecs) {
				return 0;
			}
			else if (this->Timers[iPad][iKeyVal].fLastRepeatTime == 0.0f) {
				this->Timers[iPad][iKeyVal].fLastRepeatTime = this->fRepeatDelaySecs;
				return uiVal;
			}
			else if ((this->Timers[iPad][iKeyVal].fTotalHoldTime - this->Timers[iPad][iKeyVal].fLastRepeatTime) <= this->fRepeatRateSecs) {
				return 0;
			}
			else {
				this->Timers[iPad][iKeyVal].fLastRepeatTime = this->Timers[iPad][iKeyVal].fLastRepeatTime + this->fRepeatRateSecs;
				return uiVal;
			}
		}
		else {
			this->Timers[iPad][iKeyVal].bInitialPressHandled = true;
			return uiVal;
		}
	}

	bool ButtonPressed(int32_t iPad, uint8_t u8Action) {
		if (u8Action == 0xFF) {
			return this->JoyPads[iPad].nButtonsPressed != 0;
		}

		if (this->bIsMenuDisplayed[iPad] && u8Action > this->u8MenuAction) {
			return 0;
		}

		uint32_t uRaw = this->JoypadMap[this->JoyPads[iPad].u8MappingValue][u8Action];
		uint32_t uSwapped = (u8Action > this->u8MenuAction) ? this->ApplyButtonSwap(iPad, uRaw) : uRaw;
		return (uSwapped & this->JoyPads[iPad].nButtonsPressed) != 0;
	}

	bool ButtonReleased(int32_t iPad, uint8_t u8Action) {
		if (this->bIsMenuDisplayed[iPad] && u8Action > this->u8MenuAction)
			return false;

		uint32_t uRaw = this->JoypadMap[this->JoyPads[iPad].u8MappingValue][u8Action];
		uint32_t uSwapped = (u8Action > this->u8MenuAction) ? ApplyButtonSwap(iPad, uRaw) : uRaw;
		return (uSwapped & this->JoyPads[iPad].nButtonsReleased) != 0;
	}

	bool ButtonDown(int32_t iPad, uint8_t u8Action) {
		if (u8Action == 0xFF) {
			return this->JoyPads[iPad].uButtons != 0;
		}

		if (this->bIsMenuDisplayed[iPad] && u8Action > this->u8MenuAction) {
			return false;
		}

		uint32_t uRaw = this->JoypadMap[this->JoyPads[iPad].u8MappingValue][u8Action];
		uint32_t uSwapped = (u8Action > this->u8MenuAction) ? this->ApplyButtonSwap(iPad, uRaw) : uRaw;
		return (uSwapped & this->JoyPads[iPad].uButtons) != 0;
	}

	uint32_t GetRawButtons(int32_t iPad) {
		if (iPad < 0 || iPad >= MAX_JOYPADS) return 0;
		return this->JoyPads[iPad].uButtons;
	}

	uint32_t GetRawButtonsPressed(int32_t iPad) {
		if (iPad < 0 || iPad >= MAX_JOYPADS) {
			return 0;
		}
		return this->JoyPads[iPad].nButtonsPressed;
	}

	float GetJoypadStick_LX(int32_t iPad, bool bCheckMenuDisplay = true) {
		if (bCheckMenuDisplay && this->bIsMenuDisplayed[iPad]) {
			return 0.0f;
		}

		return *this->JoyPads[iPad].pfLeftThumbXAxisMap * this->JoyPads[iPad].fSensitivity;
	}
	float GetJoypadStick_LY(int32_t iPad, bool bCheckMenuDisplay = true) {
		if (bCheckMenuDisplay && this->bIsMenuDisplayed[iPad]) {
			return 0.0f;
		}

		return *this->JoyPads[iPad].pfLeftThumbYAxisMap * this->JoyPads[iPad].fSensitivity;
	}
	float GetJoypadStick_RX(int32_t iPad, bool bCheckMenuDisplay = true) {
		if (bCheckMenuDisplay && this->bIsMenuDisplayed[iPad]) {
			return 0.0f;
		}

		return *this->JoyPads[iPad].pfRightThumbXAxisMap * this->JoyPads[iPad].fSensitivity;
	}
	float GetJoypadStick_RY(int32_t iPad, bool bCheckMenuDisplay = true) {
		if (bCheckMenuDisplay && this->bIsMenuDisplayed[iPad]) {
			return 0.0f;
		}

		return *this->JoyPads[iPad].pfRightThumbYAxisMap * this->JoyPads[iPad].fSensitivity;
	}
	uint8_t GetJoypadLTrigger(int32_t iPad, bool bCheckMenuDisplay = true) {
		if (bCheckMenuDisplay && this->bIsMenuDisplayed[iPad])
		{
			return 0;
		}

		return *this->JoyPads[iPad].pu8LeftTriggerAxisMap;
	}
	uint8_t GetJoypadRTrigger(int32_t iPad, bool bCheckMenuDisplay = true) {
		if (bCheckMenuDisplay && this->bIsMenuDisplayed[iPad])
		{
			return 0;
		}

		return *this->JoyPads[iPad].pu8RightTriggerAxisMap;
	}

	void SetMenuDisplayed(int32_t iPad, bool value) {
		this->bIsMenuDisplayed[iPad] = value;
	}

	void SetKeyRepeatRate(float fRepeatDelaySecs, float fRepeatRateSecs) {
		this->fRepeatDelaySecs = fRepeatDelaySecs;
		this->fRepeatRateSecs = fRepeatRateSecs;
	}

	void SetDebugSequence(const char const* szSeqA, int32_t(*func)(void*), void* pParam) {
		size_t iLen = strlen(szSeqA);

		this->szDebugSequenceName = (char*)malloc(iLen);
		SDL_assert(this->szDebugSequenceName == nullptr);

		memcpy(this->szDebugSequenceName, szSeqA, iLen * sizeof(char));

		this->pDebugSequenceFn = func;
		this->pDebugSequenceParam = pParam;
	}

	float GetIdleSeconds(int32_t iPad) const {
		// @CDevJoud: size_t SHOULD always be an 8 byte, however if there is a bug in this code
		// then u are compiling the game for x86 (32-bit) architecture which isnt supported and shouldnt be able to!
		size_t qwDeltaTime = 0;
		QueryPerformanceCounter(&qwDeltaTime);

		size_t fElapsedTime = this->n64LastActivityTime[iPad];
		uint64_t qwNewTime = qwDeltaTime - fElapsedTime;

		return this->fTickToSeconds * (qwDeltaTime - fElapsedTime);
	}

	void SetButtonSwapEnabled(int32_t iPad, int32_t iSlot, bool bEnabled) {
		if (iPad < 0 || iPad >= MAX_JOYPADS) return;
		if (iSlot < 0 || iSlot >= MAX_SWAP_SLOTS) return;
		this->bSwapEnabled[iPad][iSlot] = bEnabled;
	}

	void AddMapButtonSwap(int32_t iPad, int32_t iSlot, int32_t iEntry, uint32_t uiBtnFrom, uint32_t uiBtnTo) {
		
		if (iPad   < 0 || iPad   >= MAX_JOYPADS		) return;
		if (iSlot  < 0 || iSlot  >= MAX_SWAP_SLOTS	) return;
		if (iEntry < 0 || iEntry >= MAX_SWAP_ENTRIES) return;
		
		this->SwapTable[iPad][iSlot][iEntry].btnFrom = uiBtnFrom;
		this->SwapTable[iPad][iSlot][iEntry].btnTo	 = uiBtnTo;

		if (iEntry >= this->nSwapEntryCount[iPad][iSlot]) {
			this->nSwapEntryCount[iPad][iSlot] = iEntry + 1;
		}

	}

private:
	JoyPad JoyPads[MAX_JOYPADS];

	int32_t nDeadzone;
	int32_t nMovementRangeMax;
	int32_t nEffectiveRange;
	int32_t nHalfRange;
	float fEffectiveRange;

	uint8_t u8InputState;
	uint8_t u8JoypadMap;
	uint8_t u8JoypadMapAction;
	uint8_t u8MenuAction;

	uint32_t** JoypadMap;
	//uint32_t* JoypadMap;
	bool bJoypadMapArrayIsSetup;

	struct SwapEntry {
		uint32_t btnFrom;
		uint32_t btnTo;
	};
	bool bSwapEnabled[MAX_JOYPADS][MAX_SWAP_SLOTS];
	int nSwapEntryCount[MAX_JOYPADS][MAX_SWAP_SLOTS];
	SwapEntry SwapTable[MAX_JOYPADS][MAX_SWAP_SLOTS][MAX_SWAP_ENTRIES];

	uint32_t uSigninJoypadMask;
	bool bIsMenuDisplayed[MAX_JOYPADS];

	//no need for force feedback
	/*CForceFeedback m_ForceFeedback;
	CKeyboard m_Keyboard;*/

	float fTickToSeconds;
	float fRepeatDelaySecs;
	float fRepeatRateSecs;

	TimeInfo Timers[MAX_JOYPADS][24];
	uint64_t n64LastActivityTime[MAX_JOYPADS];

	//Not sure for these data. might be removed later.
	char* szDebugSequenceName;
	uint32_t uDebugSequenceIndex;
	int (*pDebugSequenceFn)(void*);
	void* pDebugSequenceParam;

private:
	bool bSDLInitialized = false;

	// throttle pad scanning to every 30 ticks to avoid excessive CPU usage
	const int kPadScanIntervalTicks = 30;
	int nPadScanCounters[MAX_JOYPADS] = { 0 };
};

struct _4JInputInitializer {
	_4JInputInitializer() {
		if (impl == nullptr) {
			impl = new pImpl();
		}
	}

	~_4JInputInitializer() {
		if (impl != nullptr) {
			delete impl;
			impl = nullptr;
		}
	}

	pImpl* impl = nullptr;
}instance;

C_4JInput InputManager;

void C_4JInput::Initialise(
	int32_t nInputState, 
	uint8_t u8Map, 
	uint8_t u8Action, 
	uint8_t u8MenuAction) {
	instance.impl->Initialize(
		nInputState,
		u8Map,
		u8Action,
		u8MenuAction
	);
}

void C_4JInput::Tick(void) {
	instance.impl->Tick();
}

void C_4JInput::SetDeadzoneAndMovementRange(
	uint32_t deadzone, 
	uint32_t move
) {
	instance.impl->SetDeadzoneAndMovementRange(deadzone, move);
}

void C_4JInput::SetGameJoypadMaps(
	uint8_t ucMap, 
	uint8_t ucAction, 
	uint32_t uiActionVal
) {
	instance.impl->SetGameJoypadMaps(ucMap, ucAction, uiActionVal);
}

uint32_t C_4JInput::GetGameJoypadMaps(
	uint8_t ucMap, 
	uint8_t ucAction
) {
	return instance.impl->GetGameJoypadMaps(ucMap, ucAction);
}

uint32_t C_4JInput::ApplyButtonSwap(
	int32_t nPad,
	uint32_t unInput
) {
	if (nPad >= 0 && nPad <= 0) {
		return instance.impl->ApplyButtonSwap(nPad, unInput);
	}
	return unInput;
}

void C_4JInput::SetJoypadSensitivity(
	int32_t nPad, 
	float fSensitivity
) {
	if (nPad >= 0 && nPad <= 0) {
		instance.impl->SetJoypadSensitivity(nPad, fSensitivity);
	}
}

void C_4JInput::SetJoypadMapVal(
	int32_t nPad,
	uint8_t u8Map
) {
	instance.impl->SetJoypadMapValue(nPad, u8Map);
}

uint8_t C_4JInput::GetJoypadMapVal(
	int32_t iPad
) {
	return instance.impl->GetJoypadMapValue(iPad);
}

void C_4JInput::SetJoypadStickAxisMap(
	int32_t iPad,
	uint32_t uiForm,
	uint32_t uiTo
) {
	return instance.impl->SetJoypadStickAxisMap(iPad, uiForm, uiTo);
}

void C_4JInput::SetJoypadStickTriggerMap(
	int32_t iPad,
	uint32_t uiFrom,
	uint32_t uiTo
) {
	return instance.impl->SetJoypadStickTriggerMap(iPad, uiFrom, uiTo);
}

bool C_4JInput::IsPadConnected(int32_t iPad) {
	return instance.impl->IsPadConnected(iPad);
}

uint32_t C_4JInput::GetValue(
	int32_t iPad,
	uint8_t u8Action,
	bool bRepeat
) {
	return instance.impl->GetValue(iPad, u8Action, bRepeat);
}

bool C_4JInput::ButtonPressed(
	int32_t iPad,
	uint8_t ucAction
) {
	return instance.impl->ButtonPressed(iPad, ucAction);
}

bool C_4JInput::ButtonReleased(
	int32_t iPad,
	uint8_t u8Action
) {
	return instance.impl->ButtonReleased(iPad, u8Action);
}

bool C_4JInput::ButtonDown(
	int32_t iPad,
	uint8_t u8Action
) {
	return instance.impl->ButtonDown(iPad, u8Action);
}

uint32_t C_4JInput::GetRawButtons(int32_t iPad) {
	return instance.impl->GetRawButtons(iPad);
}

uint32_t C_4JInput::GetRawButtonsPressed(int32_t iPad) {
	return instance.impl->GetRawButtonsPressed(iPad);
}

float C_4JInput::GetJoypadStick_LX(
	int32_t iPad, 
	bool bCheckMenuDisplay
) {
	return instance.impl->GetJoypadStick_LX(iPad, bCheckMenuDisplay);
}

float C_4JInput::GetJoypadStick_LY(
	int32_t iPad, 
	bool bCheckMenuDisplay
) {
	return instance.impl->GetJoypadStick_LY(iPad, bCheckMenuDisplay);
}

float C_4JInput::GetJoypadStick_RX(
	int32_t iPad, 
	bool bCheckMenuDisplay
) {
	return instance.impl->GetJoypadStick_RX(iPad, bCheckMenuDisplay);
}

float C_4JInput::GetJoypadStick_RY(
	int32_t iPad, 
	bool bCheckMenuDisplay
) {
	return instance.impl->GetJoypadStick_RY(iPad, bCheckMenuDisplay);
}

uint8_t C_4JInput::GetJoypadLTrigger(
	int32_t iPad, 
	bool bCheckMenuDisplay
) {
	return instance.impl->GetJoypadLTrigger(iPad, bCheckMenuDisplay);
}

uint8_t C_4JInput::GetJoypadRTrigger(
	int32_t iPad, 
	bool bCheckMenuDisplay
) {
	return instance.impl->GetJoypadRTrigger(iPad, bCheckMenuDisplay);
}

void C_4JInput::SetMenuDisplayed(
	int32_t iPad,
	bool value
) {
	return instance.impl->SetMenuDisplayed(iPad, value);
}

void C_4JInput::SetKeyRepeatRate(
	float fRepeatDelay, 
	float fRepeateRate
) {
	return instance.impl->SetKeyRepeatRate(fRepeatDelay, fRepeateRate);
}

void C_4JInput::SetDebugSequence(
	const char const* szSeqA,
	int32_t(*Func)(void*), 
	void* pParam
) {
	return instance.impl->SetDebugSequence(szSeqA, Func, pParam);
}

float C_4JInput::GetIdleSeconds(int32_t iPad) {
	return instance.impl->GetIdleSeconds(iPad);
}

void C_4JInput::SetButtonSwapEnabled(
	int32_t iPad, 
	int32_t iSlot, 
	bool bEnabled
) {
	instance.impl->SetButtonSwapEnabled(iPad, iSlot, bEnabled);
}

void C_4JInput::AddMapButtonSwap(
	int32_t iPad, 
	int32_t iSlot, 
	int32_t iEntry, 
	uint32_t uiBtnFrom, 
	uint32_t uiBtnTo
) {
	instance.impl->AddMapButtonSwap(iPad, iSlot, iEntry, uiBtnFrom, uiBtnTo);
}

/*
* @CDevJoud: This methods down below are left empty as we dont need them.
*/

EKeyboardResult C_4JInput::RequestKeyboard(
	const wchar_t* Title, 
	const wchar_t* Text, 
	unsigned int dwPad, 
	unsigned int uiMaxChars, 
	int(*Func)(void*, const bool), 
	void* lpParam, 
	C_4JInput::EKeyboardMode eMode
) {
	(void)Title; (void)Text; (void)dwPad; (void)uiMaxChars; (void)lpParam; (void)eMode;
	return EKeyboardResult();
}

void C_4JInput::GetText(unsigned short* UTF16String) {
	(void)UTF16String;
}

bool C_4JInput::VerifyStrings(
	wchar_t** pwStringA, 
	int iStringC, 
	int(*Func)(void*, STRING_VERIFY_RESPONSE*), 
	void* lpParam
) {
	(void)pwStringA; (void)iStringC; (void)Func; (void)lpParam;
	return false;
}

void C_4JInput::CancelQueuedVerifyStrings(
	int(*Func)(void*, STRING_VERIFY_RESPONSE*), 
	void* lpParam
) {
	(void)Func;
	(void)lpParam;
}

void C_4JInput::CancelAllVerifyInProgress(void) {}