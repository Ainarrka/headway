package io.github.ainarrka.headway.call;

import android.Manifest;
import android.content.Intent;
import android.net.Uri;
import android.telecom.TelecomManager;
import com.getcapacitor.JSObject;
import com.getcapacitor.PermissionState;
import com.getcapacitor.Plugin;
import com.getcapacitor.PluginCall;
import com.getcapacitor.PluginMethod;
import com.getcapacitor.annotation.CapacitorPlugin;
import com.getcapacitor.annotation.Permission;
import com.getcapacitor.annotation.PermissionCallback;

/**
 * Call.dial({ number }) starts the call at once and asks for the loudspeaker.
 * The app shows its own confirmation first. Android does not let apps call emergency
 * numbers this way, so 112 and 103 always go through the dialler instead.
 */
@CapacitorPlugin(name = "Call", permissions = @Permission(alias = "call", strings = { Manifest.permission.CALL_PHONE }))
public class CallPlugin extends Plugin {

    @PluginMethod
    public void dial(PluginCall call) {
        String number = call.getString("number", "");
        if (number == null || !number.matches("\\+[0-9]{10,15}")) {
            call.reject("bad number");
            return;
        }
        if (getPermissionState("call") == PermissionState.GRANTED) {
            start(call);
        } else {
            requestPermissionForAlias("call", call, "afterPermission");
        }
    }

    @PermissionCallback
    private void afterPermission(PluginCall call) {
        if (getPermissionState("call") == PermissionState.GRANTED) {
            start(call);
        } else {
            call.reject("permission denied");
        }
    }

    private void start(PluginCall call) {
        Intent intent = new Intent(Intent.ACTION_CALL, Uri.fromParts("tel", call.getString("number"), null));
        intent.putExtra(TelecomManager.EXTRA_START_CALL_WITH_SPEAKERPHONE, true);
        try {
            getActivity().startActivity(intent);
            call.resolve(new JSObject());
        } catch (RuntimeException e) {
            call.reject("cannot call: " + e.getMessage());
        }
    }
}
