package com.web2native;

import android.content.Intent;
import android.os.Bundle;
import android.view.View;
import android.widget.LinearLayout;
import androidx.activity.OnBackPressedCallback;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;
import com.google.android.material.appbar.MaterialToolbar;
import com.google.android.material.color.DynamicColors;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;

/** Pantalla que abre assets/app.w2n. */
public class W2NActivity extends AppCompatActivity {
    private W2NHost host; private MaterialToolbar bar;
    @Override protected void onCreate(Bundle b) {
        DynamicColors.applyToActivityIfAvailable(this); super.onCreate(b); host = new W2NHost(this); LinearLayout root = new LinearLayout(this); root.setOrientation(LinearLayout.VERTICAL); bar = new MaterialToolbar(this); bar.setVisibility(View.GONE); root.addView(bar, new LinearLayout.LayoutParams(-1, -2)); root.addView(host, new LinearLayout.LayoutParams(-1, 0, 1)); setContentView(root);
        host.menuChanged = () -> { bar.setTitle(getTitle()); bar.getMenu().clear(); host.fillMenu(bar.getMenu(), host.menu); bar.setVisibility(host.menu.isEmpty() ? View.GONE : View.VISIBLE); };  // w2n.menu aparece en una barra superior de Material
        // El contenido evita las barras del sistema y el teclado.
        ViewCompat.setOnApplyWindowInsetsListener(root, (v, w) -> { Insets i = w.getInsets(WindowInsetsCompat.Type.systemBars() | WindowInsetsCompat.Type.ime() | WindowInsetsCompat.Type.displayCutout()); v.setPadding(i.left, i.top, i.right, i.bottom); return WindowInsetsCompat.CONSUMED; });
        try (InputStream i = getAssets().open("app.w2n")) { ByteArrayOutputStream o = new ByteArrayOutputStream(); byte[] q = new byte[65536]; int n; while ((n = i.read(q)) > 0) o.write(q, 0, n); host.open(o.toByteArray(), getIntent().getStringExtra("page")); } catch (IOException e) { throw new IllegalStateException("falta assets/app.w2n", e); }
        getOnBackPressedDispatcher().addCallback(this, new OnBackPressedCallback(true) { @Override public void handleOnBackPressed() { if (!host.back()) finish(); } });
    }
    @Override protected void onActivityResult(int c, int r, Intent d) { if (!host.onFileResult(c, r, d)) super.onActivityResult(c, r, d); }
    @Override public void onRequestPermissionsResult(int c, String[] p, int[] g) { super.onRequestPermissionsResult(c, p, g); host.onPermissions(c); }
    @Override protected void onDestroy() { host.close(); super.onDestroy(); }
}
