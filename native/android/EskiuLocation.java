// <location> on Android: LocationManager, after the runtime permission. location.c calls
// start and stop; positions and failures go to the "location" channel (src/location.esk).
package org.eskiu.location;

import android.Manifest;
import android.app.Activity;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.os.Bundle;
import android.os.Looper;
import android.os.SystemClock;
import java.util.ArrayList;
import java.util.Locale;
import org.eskiu.ui.UiActivity;

public final class EskiuLocation {
    private static LocationListener listener;
    private static boolean running;
    // The providers `listener` listens to, and what hears the user turning providers on and off.
    private static ArrayList<String> current;
    // The last fix of the GPS.
    private static Location precise;
    // The age at which a known position is too old to give at the start, and how long the GPS is
    // waited for before the network's fixes count, in nanoseconds.
    private static final long RECENT = 120_000_000_000L;
    private static final long QUIET = 10_000_000_000L;
    private static BroadcastReceiver changes;

    public static void setup() {}

    // location_supported (location.c): the device has a location service.
    public static boolean supported() {
        android.app.Activity activity = org.eskiu.ui.UiActivity.current();
        return activity != null && activity.getPackageManager().hasSystemFeature(android.content.pm.PackageManager.FEATURE_LOCATION);
    }

    public static void start(boolean precise) {
        Activity activity = UiActivity.current();
        if (activity == null) return;
        activity.runOnUiThread(() -> {
            running = true;
            // Android 12 and later ignores a request for the fine permission alone, and the user
            // may allow only the approximate location: that is enough to start.
            String[] permissions = precise
                ? new String[] {Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION}
                : new String[] {Manifest.permission.ACCESS_COARSE_LOCATION};
            UiActivity.requestPermissions(permissions, all -> {
                if (!running) return;
                boolean fine = allowed(activity, Manifest.permission.ACCESS_FINE_LOCATION);
                if (!fine && !allowed(activity, Manifest.permission.ACCESS_COARSE_LOCATION)) {
                    UiActivity.emit("location", "denied");
                    return;
                }
                stopUpdates(activity);
                watch(activity, precise && fine);
                begin(activity, precise && fine);
            });
        });
    }

    private static boolean allowed(Context context, String permission) {
        return context.checkSelfPermission(permission) == android.content.pm.PackageManager.PERMISSION_GRANTED;
    }

    // Location turned on or off in the system's settings: choose the provider again.
    private static void watch(Activity activity, boolean precise) {
        changes = new BroadcastReceiver() {
            @Override public void onReceive(Context context, Intent intent) { if (running) begin(activity, precise); }
        };
        activity.getApplicationContext().registerReceiver(changes, new IntentFilter(LocationManager.PROVIDERS_CHANGED_ACTION));
    }

    // Listens to the GPS and the network when precise (indoors there is no GPS), else to the
    // network's, or to the GPS when it is the only one.
    @SuppressWarnings("MissingPermission")
    private static void begin(Activity activity, boolean precise) {
        LocationManager manager = (LocationManager)activity.getSystemService(Context.LOCATION_SERVICE);
        // Before Android 12 the GPS is closed to an app with the approximate permission only.
        boolean gps = manager.isProviderEnabled(LocationManager.GPS_PROVIDER) &&
            (android.os.Build.VERSION.SDK_INT >= 31 || allowed(activity, android.Manifest.permission.ACCESS_FINE_LOCATION));
        boolean network = manager.isProviderEnabled(LocationManager.NETWORK_PROVIDER);
        ArrayList<String> providers = new ArrayList<>();
        if (gps && (precise || !network)) providers.add(LocationManager.GPS_PROVIDER);
        if (network) providers.add(LocationManager.NETWORK_PROVIDER);
        if (!providers.isEmpty() && providers.equals(current)) return;
        stopListening(activity);
        if (providers.isEmpty()) { UiActivity.emit("location", "unavailable"); return; }
        current = providers;
        listener = new LocationListener() {
            @Override public void onLocationChanged(Location fix) { if (running) take(fix); }
            @Override public void onStatusChanged(String name, int status, Bundle extras) {}
            @Override public void onProviderEnabled(String name) {}
            @Override public void onProviderDisabled(String name) {}
        };
        Location last = null;
        for (String provider : providers) {
            Location known = manager.getLastKnownLocation(provider);
            if (known != null && age(known) < RECENT && (last == null || age(known) < age(last))) last = known;
        }
        if (last != null) take(last);
        for (String provider : providers) manager.requestLocationUpdates(provider, 1000, 0, listener, Looper.getMainLooper());
    }

    // Nanoseconds since the fix, by the clock that does not change.
    private static long age(Location fix) { return SystemClock.elapsedRealtimeNanos() - fix.getElapsedRealtimeNanos(); }

    // A network fix between two of the GPS would make the position jump: it counts when the
    // GPS has been quiet for a while, or when it is the finer one.
    private static void take(Location fix) {
        boolean gps = LocationManager.GPS_PROVIDER.equals(fix.getProvider());
        if (!gps && precise != null && age(precise) < QUIET && fix.getAccuracy() >= precise.getAccuracy()) return;
        if (gps) precise = fix;
        emit(fix);
    }

    private static void emit(Location fix) {
        String altitude = fix.hasAltitude() ? String.format(Locale.US, "%.2f", fix.getAltitude()) : "-";
        UiActivity.emit("location", String.format(Locale.US, "fix %.7f %.7f %.2f %s %.2f %.2f %d", fix.getLatitude(),
            fix.getLongitude(), fix.hasAccuracy() ? fix.getAccuracy() : 0f, altitude, fix.hasSpeed() ? fix.getSpeed() : -1f,
            fix.hasBearing() ? fix.getBearing() : -1f, fix.getTime()));
    }

    private static void stopUpdates(Activity activity) {
        if (changes != null) { activity.getApplicationContext().unregisterReceiver(changes); changes = null; }
        stopListening(activity);
    }

    private static void stopListening(Activity activity) {
        current = null;
        precise = null;
        if (listener == null) return;
        ((LocationManager)activity.getSystemService(Context.LOCATION_SERVICE)).removeUpdates(listener);
        listener = null;
    }

    public static void stop() {
        Activity activity = UiActivity.current();
        if (activity == null) return;
        activity.runOnUiThread(() -> {
            running = false;
            stopUpdates(activity);
        });
    }
}
