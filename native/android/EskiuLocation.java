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
import java.util.Locale;
import org.eskiu.ui.UiActivity;

public final class EskiuLocation {
    private static LocationListener listener;
    private static boolean running;
    // The provider `listener` listens to, and what hears the user turning providers on and off.
    private static String current;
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

    // The provider for the accuracy asked: GPS when precise and on, else the network's.
    @SuppressWarnings("MissingPermission")
    private static void begin(Activity activity, boolean precise) {
        LocationManager manager = (LocationManager)activity.getSystemService(Context.LOCATION_SERVICE);
        String provider = null;
        // Before Android 12 the GPS is closed to an app with the approximate permission only.
        boolean gps = manager.isProviderEnabled(LocationManager.GPS_PROVIDER) &&
            (android.os.Build.VERSION.SDK_INT >= 31 || allowed(activity, android.Manifest.permission.ACCESS_FINE_LOCATION));
        if (precise && gps) provider = LocationManager.GPS_PROVIDER;
        else if (manager.isProviderEnabled(LocationManager.NETWORK_PROVIDER)) provider = LocationManager.NETWORK_PROVIDER;
        else if (gps) provider = LocationManager.GPS_PROVIDER;
        if (provider != null && provider.equals(current)) return;
        stopListening(activity);
        if (provider == null) { UiActivity.emit("location", "unavailable"); return; }
        current = provider;
        listener = new LocationListener() {
            @Override public void onLocationChanged(Location fix) { if (running) emit(fix); }
            @Override public void onStatusChanged(String name, int status, Bundle extras) {}
            @Override public void onProviderEnabled(String name) {}
            @Override public void onProviderDisabled(String name) {}
        };
        Location last = manager.getLastKnownLocation(provider);
        if (last != null) emit(last);
        manager.requestLocationUpdates(provider, 1000, 0, listener, Looper.getMainLooper());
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
