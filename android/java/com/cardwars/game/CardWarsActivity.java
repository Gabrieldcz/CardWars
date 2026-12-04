package com.cardwars.game;

import android.app.AlertDialog;
import android.app.NativeActivity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.DialogInterface;
import android.os.Build;
import android.os.Bundle;
import android.text.InputFilter;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.TextView;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicReference;

public class CardWarsActivity extends NativeActivity {
    static {
        System.loadLibrary("cardwars");
    }

    private static native void nativeOnTextInput(int fieldId, String text, boolean accepted);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().setDecorFitsSystemWindows(false);
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
            getWindow().setAttributes(lp);
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }
        applyImmersiveMode();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            applyImmersiveMode();
        }
    }

    @SuppressWarnings("deprecation")
    void applyImmersiveMode() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            WindowInsetsController ctrl = getWindow().getInsetsController();
            if (ctrl != null) {
                ctrl.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                ctrl.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            View decor = getWindow().getDecorView();
            decor.setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_FULLSCREEN
            );
        }
    }

    private static final class TextDialogRunner implements Runnable {
        private final CardWarsActivity act;
        private final int fieldId;
        private final String title;
        private final String current;
        private final boolean ipOnly;
        private final int maxLen;
        private boolean delivered;
        private EditText input;
        private AlertDialog dlg;

        TextDialogRunner(CardWarsActivity act, int fieldId, String title, String current, boolean ipOnly, int maxLen) {
            this.act = act;
            this.fieldId = fieldId;
            this.title = title;
            this.current = current != null ? current : "";
            this.ipOnly = ipOnly;
            this.maxLen = maxLen;
        }

        void finishInput(boolean accepted) {
            if (delivered) return;
            delivered = true;
            act.hideSoftKeyboard(input);
            String val = accepted && input != null ? input.getText().toString() : current;
            nativeOnTextInput(fieldId, val, accepted);
        }

        @Override
        public void run() {
            input = new EditText(act);
            input.setSingleLine(true);
            input.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
            if (ipOnly) {
                input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
                input.setHint("ex.: 26.123.45.67");
            } else {
                input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
            }
            if (maxLen > 0) {
                input.setFilters(new InputFilter[] { new InputFilter.LengthFilter(maxLen) });
            }
            input.setText(current);
            input.setSelection(current.length());

            AlertDialog.Builder builder = new AlertDialog.Builder(act, android.R.style.Theme_DeviceDefault_Dialog_Alert);
            builder.setTitle(title != null ? title : "Digite");
            builder.setView(input);
            builder.setPositiveButton("OK", new OkClick(this));
            builder.setNegativeButton("Cancelar", new CancelClick(this));
            if (ipOnly) {
                builder.setNeutralButton("Colar", null);
            }

            dlg = builder.create();
            dlg.setOnCancelListener(new DialogCancel(this));
            dlg.setOnDismissListener(new DialogDismiss(act));
            if (dlg.getWindow() != null) {
                dlg.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
            }
            dlg.show();

            if (ipOnly) {
                View neutral = dlg.getButton(AlertDialog.BUTTON_NEUTRAL);
                if (neutral != null) {
                    neutral.setOnClickListener(new PasteClick(act, input, maxLen > 0 ? maxLen : 15));
                }
            }
            input.setOnEditorActionListener(new DoneAction(this));
            input.requestFocus();
            InputMethodManager imm = (InputMethodManager) act.getSystemService(Context.INPUT_METHOD_SERVICE);
            if (imm != null) imm.showSoftInput(input, InputMethodManager.SHOW_IMPLICIT);
        }
    }

    private static final class OkClick implements DialogInterface.OnClickListener {
        private final TextDialogRunner r;
        OkClick(TextDialogRunner r) { this.r = r; }
        @Override public void onClick(DialogInterface d, int w) { r.finishInput(true); }
    }

    private static final class CancelClick implements DialogInterface.OnClickListener {
        private final TextDialogRunner r;
        CancelClick(TextDialogRunner r) { this.r = r; }
        @Override public void onClick(DialogInterface d, int w) { r.finishInput(false); }
    }

    private static final class DialogCancel implements DialogInterface.OnCancelListener {
        private final TextDialogRunner r;
        DialogCancel(TextDialogRunner r) { this.r = r; }
        @Override public void onCancel(DialogInterface d) { r.finishInput(false); }
    }

    private static final class DialogDismiss implements DialogInterface.OnDismissListener {
        private final CardWarsActivity act;
        DialogDismiss(CardWarsActivity act) { this.act = act; }
        @Override public void onDismiss(DialogInterface d) { act.applyImmersiveMode(); }
    }

    private static final class PasteClick implements View.OnClickListener {
        private final CardWarsActivity act;
        private final EditText input;
        private final int limit;
        PasteClick(CardWarsActivity act, EditText input, int limit) {
            this.act = act;
            this.input = input;
            this.limit = limit;
        }
        @Override public void onClick(View v) {
            String clip = act.readClipboardOnUiThread();
            if (clip != null) {
                StringBuilder clean = new StringBuilder();
                for (int i = 0; i < clip.length() && clean.length() < limit; i++) {
                    char c = clip.charAt(i);
                    if ((c >= '0' && c <= '9') || c == '.') clean.append(c);
                }
                input.setText(clean.toString());
                input.setSelection(clean.length());
            }
        }
    }

    private static final class DoneAction implements TextView.OnEditorActionListener {
        private final TextDialogRunner r;
        DoneAction(TextDialogRunner r) { this.r = r; }
        @Override public boolean onEditorAction(TextView v, int actionId, KeyEvent event) {
            if (actionId == EditorInfo.IME_ACTION_DONE || actionId == EditorInfo.IME_ACTION_GO ||
                (event != null && event.getKeyCode() == KeyEvent.KEYCODE_ENTER && event.getAction() == KeyEvent.ACTION_DOWN)) {
                r.finishInput(true);
                if (r.dlg != null) r.dlg.dismiss();
                return true;
            }
            return false;
        }
    }

    private static final class SetClipRunner implements Runnable {
        private final CardWarsActivity act;
        private final String text;
        SetClipRunner(CardWarsActivity act, String text) { this.act = act; this.text = text; }
        @Override public void run() {
            try {
                ClipboardManager cm = (ClipboardManager) act.getSystemService(Context.CLIPBOARD_SERVICE);
                if (cm != null) {
                    cm.setPrimaryClip(ClipData.newPlainText("Card Wars", text != null ? text : ""));
                }
            } catch (Throwable ignored) {}
        }
    }

    private static final class GetClipRunner implements Runnable {
        private final CardWarsActivity act;
        private final AtomicReference<String> ref;
        private final CountDownLatch latch;
        GetClipRunner(CardWarsActivity act, AtomicReference<String> ref, CountDownLatch latch) {
            this.act = act;
            this.ref = ref;
            this.latch = latch;
        }
        @Override public void run() {
            try {
                ref.set(act.readClipboardOnUiThread());
            } finally {
                latch.countDown();
            }
        }
    }

    public void showTextInputDialog(int fieldId, String title, String current, boolean ipOnly, int maxLen) {
        runOnUiThread(new TextDialogRunner(this, fieldId, title, current, ipOnly, maxLen));
    }

    void hideSoftKeyboard(View v) {
        InputMethodManager imm = (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
        if (imm != null && v != null) imm.hideSoftInputFromWindow(v.getWindowToken(), 0);
    }

    String readClipboardOnUiThread() {
        try {
            ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
            if (cm != null && cm.hasPrimaryClip()) {
                ClipData clip = cm.getPrimaryClip();
                if (clip != null && clip.getItemCount() > 0) {
                    CharSequence cs = clip.getItemAt(0).coerceToText(this);
                    if (cs != null) return cs.toString();
                }
            }
        } catch (Throwable ignored) {}
        return "";
    }

    public void setClipboardText(String text) {
        runOnUiThread(new SetClipRunner(this, text));
    }

    public String getClipboardText() {
        AtomicReference<String> ref = new AtomicReference<>("");
        CountDownLatch latch = new CountDownLatch(1);
        runOnUiThread(new GetClipRunner(this, ref, latch));
        try {
            latch.await(1500, TimeUnit.MILLISECONDS);
        } catch (InterruptedException ignored) {}
        return ref.get();
    }

    public byte[] httpGetBytes(String urlStr, String userAgent, int maxBytes) {
        HttpURLConnection conn = null;
        try {
            URL url = new URL(urlStr);
            conn = (HttpURLConnection) url.openConnection();
            conn.setRequestMethod("GET");
            conn.setConnectTimeout(10000);
            conn.setReadTimeout(15000);
            conn.setInstanceFollowRedirects(true);
            if (userAgent != null && !userAgent.isEmpty()) {
                conn.setRequestProperty("User-Agent", userAgent);
            }
            int code = conn.getResponseCode();
            if (code != 200) return null;
            InputStream in = conn.getInputStream();
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[16384];
            int total = 0;
            int n;
            while ((n = in.read(buf)) > 0) {
                total += n;
                if (maxBytes > 0 && total > maxBytes) return null;
                out.write(buf, 0, n);
            }
            in.close();
            return out.toByteArray();
        } catch (Throwable ignored) {
            return null;
        } finally {
            if (conn != null) conn.disconnect();
        }
    }
}
