// <location> on Windows: the Geolocator of Windows.Devices.Geolocation, a WinRT class used
// through its COM interfaces, from a thread of its own (WinRT wants an apartment, and the UI
// thread's is not the one its events need). Each PositionChanged becomes a "fix" on the
// "location" channel; "denied" when location is off in Windows' privacy settings, for the
// device or for desktop apps, and "unavailable" when nothing can tell the position.
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <windows.devices.geolocation.h>
#include <stdio.h>
#include "ui_native.h"

typedef __x_ABI_CWindows_CDevices_CGeolocation_CIGeolocator Geolocator;
typedef __x_ABI_CWindows_CDevices_CGeolocation_CIGeoposition Geoposition;
typedef __x_ABI_CWindows_CDevices_CGeolocation_CIGeocoordinate Geocoordinate;
typedef __x_ABI_CWindows_CDevices_CGeolocation_CIPositionChangedEventArgs PositionArgs;
typedef __x_ABI_CWindows_CDevices_CGeolocation_CIStatusChangedEventArgs StatusArgs;
typedef __FITypedEventHandler_2_Windows__CDevices__CGeolocation__CGeolocator_Windows__CDevices__CGeolocation__CPositionChangedEventArgs PositionHandler;
typedef __FITypedEventHandler_2_Windows__CDevices__CGeolocation__CGeolocator_Windows__CDevices__CGeolocation__CPositionChangedEventArgsVtbl PositionVtbl;
typedef __FITypedEventHandler_2_Windows__CDevices__CGeolocation__CGeolocator_Windows__CDevices__CGeolocation__CStatusChangedEventArgs StatusHandler;
typedef __FITypedEventHandler_2_Windows__CDevices__CGeolocation__CGeolocator_Windows__CDevices__CGeolocation__CStatusChangedEventArgsVtbl StatusVtbl;
#define IID_PositionHandler IID___FITypedEventHandler_2_Windows__CDevices__CGeolocation__CGeolocator_Windows__CDevices__CGeolocation__CPositionChangedEventArgs
#define IID_StatusHandler IID___FITypedEventHandler_2_Windows__CDevices__CGeolocation__CGeolocator_Windows__CDevices__CGeolocation__CStatusChangedEventArgs

// combase.dll's functions, found when they are first needed: Windows 7 has none.
static struct {
    HRESULT(WINAPI *initialize)(RO_INIT_TYPE);
    void(WINAPI *uninitialize)(void);
    HRESULT(WINAPI *activate)(HSTRING, IInspectable **);
    HRESULT(WINAPI *reference)(PCWSTR, UINT32, HSTRING_HEADER *, HSTRING *);
} ro;

// One location_start, until its location_stop: both event handlers, counted together, since
// Windows may hold one a moment longer than the thread runs.
typedef struct Run {
    PositionHandler position;
    StatusHandler status;
    LONG refs;
    volatile LONG live;
    int precise;
    HANDLE stop;
} Run;

static Run *current;   // the UI thread's

static void drop(Run *run) {
    if (InterlockedDecrement(&run->refs) > 0) return;
    CloseHandle(run->stop);
    HeapFree(GetProcessHeap(), 0, run);
}

static void tell(Run *run, const char *payload) {
    if (run->live) ui_native_emit("location", payload);
}

static HRESULT query(Run *run, void *self, REFIID wanted, const IID *own, void **out) {
    if (!IsEqualIID(wanted, &IID_IUnknown) && !IsEqualIID(wanted, &IID_IAgileObject) && !IsEqualIID(wanted, own)) {
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&run->refs);
    *out = self;
    return S_OK;
}

static Run *ofPosition(PositionHandler *self) { return CONTAINING_RECORD(self, Run, position); }
static Run *ofStatus(StatusHandler *self) { return CONTAINING_RECORD(self, Run, status); }

static HRESULT STDMETHODCALLTYPE positionQuery(PositionHandler *self, REFIID id, void **out) {
    return query(ofPosition(self), self, id, &IID_PositionHandler, out);
}
static HRESULT STDMETHODCALLTYPE statusQuery(StatusHandler *self, REFIID id, void **out) {
    return query(ofStatus(self), self, id, &IID_StatusHandler, out);
}
static ULONG STDMETHODCALLTYPE positionAdd(PositionHandler *self) { return (ULONG)InterlockedIncrement(&ofPosition(self)->refs); }
static ULONG STDMETHODCALLTYPE statusAdd(StatusHandler *self) { return (ULONG)InterlockedIncrement(&ofStatus(self)->refs); }
static ULONG STDMETHODCALLTYPE positionRelease(PositionHandler *self) { drop(ofPosition(self)); return 1; }
static ULONG STDMETHODCALLTYPE statusRelease(StatusHandler *self) { drop(ofStatus(self)); return 1; }

// The value of an optional number, which it releases, or `unknown`.
static double number(__FIReference_1_DOUBLE *reference, double unknown) {
    double value = unknown;
    if (!reference) return unknown;
    if (FAILED(__FIReference_1_DOUBLE_get_Value(reference, &value)) || value != value) value = unknown;
    __FIReference_1_DOUBLE_Release(reference);
    return value;
}

static HRESULT STDMETHODCALLTYPE positionChanged(PositionHandler *self, Geolocator *from, PositionArgs *args) {
    (void)from;
    Geoposition *position = NULL;
    Geocoordinate *at = NULL;
    if (args && SUCCEEDED(args->lpVtbl->get_Position(args, &position)) && position) {
        position->lpVtbl->get_Coordinate(position, &at);
        position->lpVtbl->Release(position);
    }
    if (!at) return S_OK;
    double latitude = 0, longitude = 0, accuracy = 0;
    __FIReference_1_DOUBLE *height = NULL, *height_accuracy = NULL, *speed = NULL, *heading = NULL;
    __x_ABI_CWindows_CFoundation_CDateTime when = {0};
    HRESULT known = at->lpVtbl->get_Latitude(at, &latitude);
    if (SUCCEEDED(known)) known = at->lpVtbl->get_Longitude(at, &longitude);
    at->lpVtbl->get_Accuracy(at, &accuracy);
    at->lpVtbl->get_Altitude(at, &height);
    at->lpVtbl->get_AltitudeAccuracy(at, &height_accuracy);
    at->lpVtbl->get_Speed(at, &speed);
    at->lpVtbl->get_Heading(at, &heading);
    at->lpVtbl->get_Timestamp(at, &when);
    at->lpVtbl->Release(at);
    // A position from Wi-Fi or the network gives a height of 0 and no accuracy for it.
    double meters = number(height, 0);
    char text[32] = "-";
    if (number(height_accuracy, -1) > 0) snprintf(text, sizeof text, "%.2f", meters);
    double fast = number(speed, -1), toward = number(heading, -1);
    // From 100 ns since 1601 to milliseconds since 1970.
    long long time = when.UniversalTime / 10000 - 11644473600000LL;
    char payload[256];
    snprintf(payload, sizeof payload, "fix %.7f %.7f %.2f %s %.2f %.2f %lld", latitude, longitude, accuracy, text, fast, toward, time);
    if (SUCCEEDED(known)) tell(ofPosition(self), payload);
    return S_OK;
}

static void tellStatus(Run *run, int status) {
    if (status == PositionStatus_Disabled) tell(run, "denied");
    else if (status == PositionStatus_NoData || status == PositionStatus_NotAvailable) tell(run, "unavailable");
}

static HRESULT STDMETHODCALLTYPE statusChanged(StatusHandler *self, Geolocator *from, StatusArgs *args) {
    (void)from;
    __x_ABI_CWindows_CDevices_CGeolocation_CPositionStatus status = PositionStatus_Initializing;
    if (args) args->lpVtbl->get_Status(args, &status);
    tellStatus(ofStatus(self), status);
    return S_OK;
}

static PositionVtbl positionVtbl = {positionQuery, positionAdd, positionRelease, positionChanged};
static StatusVtbl statusVtbl = {statusQuery, statusAdd, statusRelease, statusChanged};

// A new Geolocator, on a thread that RoInitialize prepared, or null.
static Geolocator *newGeolocator(void) {
    HSTRING_HEADER header;
    HSTRING name = NULL;
    IInspectable *object = NULL;
    Geolocator *locator = NULL;
    const WCHAR *type = RuntimeClass_Windows_Devices_Geolocation_Geolocator;
    if (FAILED(ro.reference(type, (UINT32)lstrlenW(type), &header, &name))) return NULL;
    if (FAILED(ro.activate(name, &object)) || !object) return NULL;
    object->lpVtbl->QueryInterface(object, &IID___x_ABI_CWindows_CDevices_CGeolocation_CIGeolocator, (void **)&locator);
    object->lpVtbl->Release(object);
    return locator;
}

static BOOL loadRuntime(void) {
    if (ro.reference) return TRUE;
    HMODULE combase = LoadLibraryExW(L"combase.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!combase) return FALSE;
    ro.initialize = (HRESULT(WINAPI *)(RO_INIT_TYPE))(void *)GetProcAddress(combase, "RoInitialize");
    ro.uninitialize = (void(WINAPI *)(void))(void *)GetProcAddress(combase, "RoUninitialize");
    ro.activate = (HRESULT(WINAPI *)(HSTRING, IInspectable **))(void *)GetProcAddress(combase, "RoActivateInstance");
    if (!ro.initialize || !ro.uninitialize || !ro.activate) return FALSE;
    ro.reference = (HRESULT(WINAPI *)(PCWSTR, UINT32, HSTRING_HEADER *, HSTRING *))(void *)GetProcAddress(combase, "WindowsCreateStringReference");
    return ro.reference != NULL;
}

static DWORD WINAPI measure(void *data) {
    Run *run = data;
    if (FAILED(ro.initialize(RO_INIT_MULTITHREADED))) {
        tell(run, "unavailable");
        drop(run);
        return 0;
    }
    Geolocator *locator = newGeolocator();
    if (!locator) tell(run, "unavailable");
    else {
        EventRegistrationToken moved = {0}, changed = {0};
        locator->lpVtbl->put_DesiredAccuracy(locator, run->precise ? PositionAccuracy_High : PositionAccuracy_Default);
        // Windows wants one of the two: a position every second at most.
        locator->lpVtbl->put_ReportInterval(locator, 1000);
        HRESULT status = locator->lpVtbl->add_StatusChanged(locator, &run->status, &changed);
        HRESULT position = locator->lpVtbl->add_PositionChanged(locator, &run->position, &moved);
        if (FAILED(position)) tell(run, position == E_ACCESSDENIED ? "denied" : "unavailable");
        else {
            __x_ABI_CWindows_CDevices_CGeolocation_CPositionStatus now = PositionStatus_Initializing;
            if (SUCCEEDED(locator->lpVtbl->get_LocationStatus(locator, &now))) tellStatus(run, now);
            WaitForSingleObject(run->stop, INFINITE);
            locator->lpVtbl->remove_PositionChanged(locator, moved);
        }
        if (SUCCEEDED(status)) locator->lpVtbl->remove_StatusChanged(locator, changed);
        locator->lpVtbl->Release(locator);
    }
    ro.uninitialize();
    drop(run);
    return 0;
}

void location_stop(void) {
    if (!current) return;
    InterlockedExchange(&current->live, 0);
    SetEvent(current->stop);
    drop(current);
    current = NULL;
}

void location_start(int precise) {
    location_stop();
    Run *run = loadRuntime() ? HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *run) : NULL;
    if (!run) {
        ui_native_emit("location", "unavailable");
        return;
    }
    run->position.lpVtbl = &positionVtbl;
    run->status.lpVtbl = &statusVtbl;
    run->refs = 2;   // the UI thread's and the measuring thread's
    run->live = 1;
    run->precise = precise;
    run->stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    HANDLE thread = CreateThread(NULL, 0, measure, run, 0, NULL);
    current = run;
    if (thread) CloseHandle(thread);
    else {
        ui_native_emit("location", "unavailable");
        run->refs = 1;
    }
}

static DWORD WINAPI probe(void *found) {
    if (FAILED(ro.initialize(RO_INIT_MULTITHREADED))) return 0;
    Geolocator *locator = newGeolocator();
    if (locator) {
        *(int *)found = 1;
        locator->lpVtbl->Release(locator);
    }
    ro.uninitialize();
    return 0;
}

// location_supported: Windows has the Geolocator (10 and later). Asked once.
int location_native_supported(void) {
    static int answer = -1;
    if (answer >= 0) return answer;
    answer = 0;
    HANDLE thread = loadRuntime() ? CreateThread(NULL, 0, probe, &answer, 0, NULL) : NULL;
    if (thread) {
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
    }
    return answer;
}
