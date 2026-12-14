#include "touchpad_manager.h"

#include <algorithm>
//#include <windows.h>
//#include <hidsdi.h>

// Define local functions
std::string wStringToString(const wchar_t* wstr, int size);
std::string getDeviceName(HANDLE hDevice);
void getDeviceInfo(PRAWINPUTDEVICELIST pRawInputDeviceList, int index, RID_DEVICE_INFO* deviceInfo);
void getDevicePreparsedData(PRAWINPUTDEVICELIST pRawInputDeviceList, int index, PHIDP_PREPARSED_DATA devicePreparsedData);
void processRawInput(LPARAM lParam);
void getTouchpadRawInputs();
LRESULT CALLBACK touchpadWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

// Bind every method that will be used through the GDScript API
void TouchpadManager::_bind_methods() {
	godot::ClassDB::bind_method(godot::D_METHOD("get_device_list"), &TouchpadManager::get_device_list);
	godot::ClassDB::bind_method(godot::D_METHOD("get_touch_position", "index"), &TouchpadManager::get_touch_position);
	godot::ClassDB::bind_method(godot::D_METHOD("replace_window_procedure"), &TouchpadManager::replace_window_procedure);
	godot::ClassDB::bind_method(godot::D_METHOD("register_touchpads"), &TouchpadManager::register_touchpads);
	godot::ClassDB::bind_method(godot::D_METHOD("update_touchpad_inputs"), &TouchpadManager::update_touchpad_inputs);
}

// Class constructor
TouchpadManager::TouchpadManager() {
	singleton = this;
	this->touch_positions.resize(5);
	for (int i = 0; i < 5; i++) {
		this->touch_positions[i] = godot::Vector2(-1, -1);
	}
}

// Class destructor
TouchpadManager::~TouchpadManager() {
	singleton = nullptr;
}


// void TouchpadManager::_ready() {
// 	// Get the window handle of the main window (id 0)
// 	int64_t main_window_handle = DisplayServer::get_singleton()->window_get_native_handle(DisplayServer::WINDOW_HANDLE, 0);
// 	TouchpadManager::windowHandle = (HWND)IntToPtr(main_window_handle);
// 	print_line(vformat("Main window handle: %d", main_window_handle));
// }

void TouchpadManager::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			// Get the window handle of the main window (id 0)
			int64_t main_window_handle = DisplayServer::get_singleton()->window_get_native_handle(DisplayServer::WINDOW_HANDLE, 0);
			TouchpadManager::windowHandle = (HWND)IntToPtr(main_window_handle);
			//print_line(vformat("Main window handle: %d", main_window_handle));
			TouchpadManager::register_touchpads();
			TouchpadManager::replace_window_procedure();
		}
		// case NOTIFICATION_PROCESS: {
		// 	print_line("Notification process");
		// 	update_touchpad_inputs();
		// }
	}
}


// Convert from the string format used in Windows API
std::string wStringToString(const wchar_t* wstr, int size)
{
	std::string str = "";
	//str.resize(size);
	for (int i = 0; i < size; i++)
	{
		str = str + (char)wstr[i];
	}
	//wcstombs_s(&size, &str[0], str.size() + 1, wstr.c_str(), wstr.size());
	return str;
}

void getDevicePreparsedData(HANDLE hDevice, PHIDP_PREPARSED_DATA devicePreparsedData, UINT pcbSize) {
	UINT uiCommand = RIDI_PREPARSEDDATA;

	if (pcbSize > 0) {
		int bytesRead = GetRawInputDeviceInfoW(hDevice, uiCommand, devicePreparsedData, &pcbSize);
		std::cout << "Bytes read: " + std::to_string((int)bytesRead) << std::endl;
		if (bytesRead == -1)
		{
			std::cout << "Could not get preparsed data. Error code: " + std::to_string((int)GetLastError()) << std::endl;
		}
	}
}

void getDeviceInfo(HANDLE hDevice, RID_DEVICE_INFO* deviceInfo) {
	UINT uiCommand = RIDI_DEVICEINFO;
	UINT pcbSize = 0;
	int bytesRead = GetRawInputDeviceInfoW(hDevice, uiCommand, NULL, &pcbSize);

	// Using a wide character array here is extremely important, Win32 W functions use UTF-16 strings (kinda)

	if (pcbSize > 0) {
		bytesRead = GetRawInputDeviceInfoW(hDevice, uiCommand, deviceInfo, &pcbSize);
		//std::cout << "Bytes read: " + std::to_string((int)bytesRead) << std::endl;
		if (bytesRead == (UINT)-1)
		{
			print_line(vformat("ERROR: Could not get device info. Error code: %d", (int)GetLastError()));
		}
	}
}

std::string getDeviceName(HANDLE hDevice) {
	UINT uiCommand = RIDI_DEVICENAME;
	UINT pcbSize = 0;
	int bytesRead = GetRawInputDeviceInfoW(hDevice, uiCommand, NULL, &pcbSize);
	if (bytesRead == (UINT)-1)
	{
		return "";
	}

	// Using a wide character array here is extremely important, Win32 W functions use UTF-16 strings (kinda)
	wchar_t* szDeviceName = new wchar_t[pcbSize];

	if (pcbSize > 0) {
		bytesRead = GetRawInputDeviceInfoW(hDevice, uiCommand, szDeviceName, &pcbSize);
		//std::cout << "Bytes read: " + std::to_string((int)bytesRead) << std::endl;
		if (bytesRead == (UINT)-1)
		{
			print_line(vformat("ERROR: Could not get device name. Error code: %d", (int)GetLastError()));
		}
	}

	std::string deviceName = wStringToString(szDeviceName, pcbSize);
	delete[] szDeviceName;
	return deviceName;
}

int TouchpadManager::replace_window_procedure() {
	TouchpadManager::origWndProc = (WNDPROC)GetWindowLongPtrW(TouchpadManager::windowHandle, GWLP_WNDPROC);

	SetWindowLongPtrW(TouchpadManager::windowHandle, GWLP_WNDPROC, (LONG_PTR)*touchpadWndProc);

	return 0;
}

int TouchpadManager::register_touchpads() {
	if (TouchpadManager::windowHandle < 0) {
		return -1;
	}
	RAWINPUTDEVICE Rid[1];

	Rid[0].usUsagePage = HID_USAGE_PAGE_DIGITIZER;
	Rid[0].usUsage = HID_USAGE_DIGITIZER_TOUCH_PAD;
	Rid[0].dwFlags = RIDEV_INPUTSINK;
	Rid[0].hwndTarget = TouchpadManager::windowHandle;

	if (RegisterRawInputDevices(Rid, 1, sizeof(Rid[0])) == false)
	{
		//registration failed. Call GetLastError for the cause of the error.
		print_line(vformat("ERROR: Could not register touchpads. Error code: %d", (int)GetLastError()));
	}

	return 0;
}

TouchpadManager *TouchpadManager::singleton = nullptr;

TouchpadManager* TouchpadManager::get_singleton() {
	return singleton;
}

godot::Array TouchpadManager::get_device_list() {
	UINT numDevices = 0;
	godot::Array deviceList = godot::Array();
	PRAWINPUTDEVICELIST pRawInputDeviceList = NULL;
	//RAWINPUTDEVICELIST pRawInputDeviceList[16];
	while (true)
	{
		// Display error if GetRawInputDevice returns anything but zero (size of NULL argument's "array")
		if (GetRawInputDeviceList(NULL, &numDevices, sizeof(RAWINPUTDEVICELIST)) != 0)
		{
			print_line("Error: GetRawInputDeviceList failed");
		};

		// Stop if there aren't any devices
		if (numDevices == 0) break;

		pRawInputDeviceList = new RAWINPUTDEVICELIST[numDevices];
		numDevices = GetRawInputDeviceList(pRawInputDeviceList, &numDevices, sizeof(RAWINPUTDEVICELIST));
		if (GetLastError() == ERROR_INVALID_HANDLE) {
			print_line("Error: Invalid handle");
		}
		if (numDevices == (UINT)-1) {
			if (GetLastError() == ERROR_INSUFFICIENT_BUFFER)
			{
				print_line("Error: Insufficient buffer");
			}
			// Devices were added.
			delete[] pRawInputDeviceList;
			continue;
		}
		break;
	}
	for (UINT i = 0; i < numDevices; i++)
	{
		HANDLE hDevice = pRawInputDeviceList[i].hDevice;
		std::string deviceName = getDeviceName(hDevice);
		print_line("Current device name: " + godot::String(deviceName.c_str()));

		// Skip non-HID devices (mice, keyboards)
		if (pRawInputDeviceList[i].dwType != RIM_TYPEHID) {
			continue;
		}
		RID_DEVICE_INFO deviceInfo = RID_DEVICE_INFO();
		getDeviceInfo(hDevice, &deviceInfo);
		print_line(vformat("Current device usage page: %d", (int)deviceInfo.hid.usUsagePage));
		print_line(vformat("Current device usage: %d", (int)deviceInfo.hid.usUsage));
		// Skip non-digitizer non-touch pad devices
		if (deviceInfo.hid.usUsagePage != HID_USAGE_PAGE_DIGITIZER || deviceInfo.hid.usUsage != HID_USAGE_DIGITIZER_TOUCH_PAD) {
			continue;
		}
		// If you've made it this far, you're a trackpad
		print_line("Trackpad detected.");

		UINT pcbSize = 0;
		int bytesRead = GetRawInputDeviceInfoW(hDevice, RIDI_PREPARSEDDATA, NULL, &pcbSize);
		LPBYTE preparsedDataBuffer = new BYTE[pcbSize];
		PHIDP_PREPARSED_DATA devicePreparsedData = (PHIDP_PREPARSED_DATA)preparsedDataBuffer;
		getDevicePreparsedData(hDevice, devicePreparsedData, pcbSize);

		HIDP_CAPS caps = HIDP_CAPS();
		if (HidP_GetCaps(devicePreparsedData, &caps) != HIDP_STATUS_SUCCESS) {
			print_line("The specified preparsed data is invalid. ");
		}
	}
	delete[] pRawInputDeviceList;
	return deviceList;
}

WNDPROC TouchpadManager::getOrigWndProc() {
	return TouchpadManager::origWndProc;
}

godot::Vector2 TouchpadManager::get_touch_position(int index) {
	if (index < 0 || index >= 5) {
		return godot::Vector2(-1.0, -1.0);
	}
	return this->touch_positions[index];
}


void TouchpadManager::set_touch_position(int index, double x, double y) {
	TouchpadManager::touch_positions[index] = godot::Vector2(x, y);
}


LRESULT CALLBACK touchpadWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
	//print_line(vformat("Message type: %d", (int)uMsg));

	switch(uMsg)
	{
		// If the application closes, we'll lose to the reference to the original wndproc, which will cause lag before crashing.
		case WM_CLOSE:
		{
			WNDPROC origWndProc = TouchpadManager::get_singleton()->getOrigWndProc();
			SetWindowLongPtrW(hWnd, GWLP_WNDPROC, (LONG_PTR)*origWndProc);
			return CallWindowProcW(origWndProc, hWnd, uMsg, wParam, lParam);
		}
		case WM_INPUT:
		{
			processRawInput(lParam);
			break;
		}
	}

	// Call the original window procedure, chaining the callback methods
	WNDPROC origWndProc = TouchpadManager::get_singleton()->getOrigWndProc();
	return CallWindowProcW(origWndProc, hWnd, uMsg, wParam, lParam);
}

// Update touchpad positions based on a raw input message's data
void processRawInput(LPARAM lParam) {
	//print_line(vformat("Message recieved: %d", (int)uMsg));

	HRAWINPUT hRawInput = (HRAWINPUT)lParam;

	// retrieve and process data from hRawInput as needed...

	UINT dwSize;

	GetRawInputData(hRawInput, RID_INPUT, NULL, &dwSize, sizeof(RAWINPUTHEADER));
	LPBYTE rawReportBuffer = new BYTE[dwSize];

	if (GetRawInputData(hRawInput, RID_INPUT, rawReportBuffer, &dwSize, sizeof(RAWINPUTHEADER)) != dwSize) {
		print_line("Incorrect buffer size.");
	}

	RAWINPUT* raw = (RAWINPUT*)rawReportBuffer;

	//raw->header
	
	//std::string deviceName = getDeviceName(raw->header.hDevice);
	//print_line(vformat("Device Name: " +  godot::String(deviceName.c_str())));

	HANDLE hDevice = raw->header.hDevice;

	RID_DEVICE_INFO deviceInfo = RID_DEVICE_INFO();
	getDeviceInfo(hDevice, &deviceInfo);

	bool isTrackpad = false;
	if (raw->header.dwType == RIM_TYPEHID && deviceInfo.hid.usUsagePage == HID_USAGE_PAGE_DIGITIZER && deviceInfo.hid.usUsage == HID_USAGE_DIGITIZER_TOUCH_PAD) {
		isTrackpad = true;
	}
	if (isTrackpad) {
		//DWORD rawDataSize = raw->header.dwSize;
		//LPBYTE lpb = new BYTE[rawDataSize];
		//RAWINPUT* raw = (RAWINPUT*)lpb;

		//print_line(vformat("Input size: %d", (int)raw->data.hid.dwSizeHid));
		//print_line(vformat("Input count: %d", (int)raw->data.hid.dwCount));

		UINT pcbSize = 0;
		int bytesRead = GetRawInputDeviceInfoW(hDevice, RIDI_PREPARSEDDATA, NULL, &pcbSize);
		LPBYTE preparsedDataBuffer = new BYTE[pcbSize];
		PHIDP_PREPARSED_DATA devicePreparsedData = (PHIDP_PREPARSED_DATA)preparsedDataBuffer;
		getDevicePreparsedData(hDevice, devicePreparsedData, pcbSize);
		
		HIDP_CAPS caps = HIDP_CAPS();
		if (HidP_GetCaps(devicePreparsedData, &caps) != HIDP_STATUS_SUCCESS) {
			print_line("The specified preparsed data is invalid. ");
		}

		//print_line(vformat("Trackpad NumberInputButtonCaps: %d", (int)caps.NumberInputButtonCaps));
		//print_line(vformat("Trackpad NumberInputValueCaps: %d", (int)caps.NumberInputValueCaps));
		USHORT numButtonCaps = caps.NumberInputButtonCaps;
		USHORT numValueCaps = caps.NumberInputValueCaps;


		// Get Button Caps
		LPBYTE buttonCapsBuffer = new BYTE[numButtonCaps * sizeof(HIDP_BUTTON_CAPS)];
		PHIDP_BUTTON_CAPS buttonCaps = (PHIDP_BUTTON_CAPS)buttonCapsBuffer;
		
		unsigned long getButtonResult = HidP_GetButtonCaps(HidP_Input, buttonCaps, &numButtonCaps, devicePreparsedData);
		if (getButtonResult != HIDP_STATUS_SUCCESS) {
			print_line(vformat("ERROR: Get button caps failed. Error code: %d", (unsigned int)getButtonResult));
		}

		// Get Value Caps
		LPBYTE valueCapsBuffer = new BYTE[numValueCaps * sizeof(HIDP_VALUE_CAPS)];
		PHIDP_VALUE_CAPS valueCaps = (PHIDP_VALUE_CAPS)valueCapsBuffer;
		
		unsigned long getValueResult = HidP_GetValueCaps(HidP_Input, valueCaps, &numValueCaps, devicePreparsedData);
		if (getValueResult != HIDP_STATUS_SUCCESS) {
			print_line(vformat("ERROR: Get button caps failed. Error code: %d", (unsigned int)getValueResult));
		}
		
		LONG xMax = 0;
		LONG yMax = 0;
		for (int i = 0; i < numValueCaps; i++){
			if (valueCaps[i].NotRange.Usage == HID_USAGE_GENERIC_X) {
				xMax = valueCaps[i].LogicalMax;
			}
			if (valueCaps[i].NotRange.Usage == HID_USAGE_GENERIC_Y) {
				yMax = valueCaps[i].LogicalMax;
			}
		}

		//print_line(vformat("Value Caps ReportCount: %d", (unsigned int)valueCaps->ReportCount));
		
		ULONG contactCountValue = 0;
		unsigned long contactCountUsageValueResult = HidP_GetUsageValue(
			HidP_Input,
			HID_USAGE_PAGE_DIGITIZER,
			0,
			HID_USAGE_DIGITIZER_CONTACT_COUNT,
			&contactCountValue,
			devicePreparsedData,
			(PCHAR)raw->data.hid.bRawData,
			raw->data.hid.dwSizeHid
		);


		//print_line(vformat("Contact Count: %d", (unsigned int)contactCountValue));

		for (int i = 0; i < (std::min)((int)contactCountValue, 5); i++) {
			ULONG contactIdentifierValue = 0;
			unsigned long contactIdentfierValueResult = HidP_GetUsageValue(
				HidP_Input,
				HID_USAGE_PAGE_DIGITIZER,
				i + 1,
				HID_USAGE_DIGITIZER_CONTACT_IDENTIFIER,
				&contactIdentifierValue,
				devicePreparsedData,
				(PCHAR)raw->data.hid.bRawData,
				raw->data.hid.dwSizeHid
			);

			ULONG usageLength = HidP_MaxUsageListLength(HidP_Input, deviceInfo.hid.usUsagePage, devicePreparsedData);

			// Get usages
			LPBYTE usageBuffer = new BYTE[(int)(usageLength)]{0};
			PUSAGE usageList = (PUSAGE)usageBuffer;
			

			unsigned long usageResult = HidP_GetUsages(
			HidP_Input,
			deviceInfo.hid.usUsagePage,
			i + 1,
			usageList,
			&usageLength,
			devicePreparsedData,
			(PCHAR)raw->data.hid.bRawData,
			raw->data.hid.dwSizeHid
			);

			switch (usageResult)
			{
			case HIDP_STATUS_INVALID_REPORT_LENGTH:
				print_line("The report length is not valid.");
				break;
			case HIDP_STATUS_INVALID_REPORT_TYPE:
				print_line("The specified report type is not valid.");
				break;
			case HIDP_STATUS_BUFFER_TOO_SMALL:
				print_line("The UsageList buffer is too small to hold all the usages that are currently set to ON on the specified usage page.");
				break;
			case HIDP_STATUS_INCOMPATIBLE_REPORT_ID:
				print_line("The collection contains buttons on the specified usage page in a report of the specified type, but there are no such usages in the specified report.");
				break;
			case HIDP_STATUS_INVALID_PREPARSED_DATA:
				print_line("The preparsed data is not valid.");
				break;
			case HIDP_STATUS_USAGE_NOT_FOUND:
				print_line("The collection does not contain any buttons on the specified usage page in any report of the specified report type.");
				break;
			default:
				break;
			}

			bool hasTipSwitch = false;
			for (int i = 0; i < usageLength; i++) {
				//print_line(vformat("ON Button usage: %d", (unsigned int)usageList[i]));
				if (usageList[i] == HID_USAGE_DIGITIZER_TIP_SWITCH) {
					hasTipSwitch = true;
					break;
				}
				//print_line(vformat("Button usage: %d", (unsigned int)buttonCaps[i].NotRange.Usage));
			}
			if (!hasTipSwitch) {
				TouchpadManager::get_singleton()->set_touch_position(contactIdentifierValue, -1.0, -1.0);
				delete[] usageBuffer;
				continue;
			}

			
			ULONG xValue = 0;
			unsigned long positionUsageValueResult = HidP_GetUsageValue(
				HidP_Input,
				HID_USAGE_PAGE_GENERIC,
				i + 1,
				HID_USAGE_GENERIC_X,
				&xValue,
				devicePreparsedData,
				(PCHAR)raw->data.hid.bRawData,
				raw->data.hid.dwSizeHid
			);

			ULONG yValue = 0;
			positionUsageValueResult = HidP_GetUsageValue(
				HidP_Input,
				HID_USAGE_PAGE_GENERIC,
				i + 1,
				HID_USAGE_GENERIC_Y,
				&yValue,
				devicePreparsedData,
				(PCHAR)raw->data.hid.bRawData,
				raw->data.hid.dwSizeHid
			);


			TouchpadManager::get_singleton()->set_touch_position(contactIdentifierValue, (double)xValue / double(xMax), (double)yValue / double(yMax));

			delete[] usageBuffer;
		}

		delete[] valueCapsBuffer;
		delete[] buttonCapsBuffer;
		delete[] preparsedDataBuffer;
	}

	delete[] rawReportBuffer;
}

// Peeks every WM_INPUT message, getting touchpad info from the relevant events.
void getTouchpadRawInputs() {
	print_line("Getting raw inputs.");
	MSG msg = {};
	int inputs_found = 0;
	while (PeekMessageW(&msg, NULL, WM_INPUT, WM_INPUT, PM_REMOVE)) {
		processRawInput(msg.lParam);
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
		inputs_found += 1;
	}
	print_line(vformat("Inputs found: %d", inputs_found));
}

// Updates touchpad positions from raw inputs.
void TouchpadManager::update_touchpad_inputs() {
	getTouchpadRawInputs();
}