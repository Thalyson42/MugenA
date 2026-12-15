/*
 * Host test after :app:compileDebugKotlin. Run with java -ea -cp
 * "<android-json>:<app/build/tmp/kotlin-classes/debug>:<android.jar>:<kotlin-stdlib>" CheckControls.java
 * android-json (com.vaadin.external.google:android-json:0.0.20131108.vaadin1) supplies the real
 * Android org.json implementation ahead of the SDK stubs. No APK or device required.
 */
import android.content.SharedPreferences;
import io.github.thalyson42.mugen.*;
import java.lang.reflect.Proxy;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashSet;
import java.util.List;
import java.util.Map;

public class CheckControls {
    private static void invalid(Runnable action) {
        try {
            action.run();
            throw new AssertionError("Invalid preset accepted");
        } catch (IllegalArgumentException | IllegalStateException expected) {
            // Invalid paths, duplicate names, unknown commands and invalid macros.
        }
    }

    private static void presets(Path root) throws Exception {
        var a = new TouchPresets(root.toFile());
        var b = new TouchPresets(root.resolve("second").toFile());
        assert a.prepare() && b.prepare();
        var layout = TouchLayout.Companion.fromLegacy(null);
        assert layout.getButtons().size() == 8;
        assert !Commands.INSTANCE.getIds().contains(11) && !Commands.INSTANCE.getIds().contains(130);
        var legacy = TouchLayout.Companion.fromLegacy(null);
        for (var ids : List.of(List.of(11), List.of(130), List.of(4,11,5)))
            legacy.getButtons().add(new TouchButton(.5f, .5f, .1f, ids, ""));
        var migrated = TouchLayout.Companion.decode(legacy.encode());
        assert migrated.getButtons().size() == 9;
        assert migrated.getButtons().get(8).getActions().equals(List.of(4,5));
        layout.setOpacity(1.25f);
        layout.getButtons().add(new TouchButton(.5f, .5f, .1f, List.of(1,4,5), "Combo"));
        for (int id : Commands.INSTANCE.getIds()) {
            layout.getButtons().add(new TouchButton(.4f, .6f, .1f, List.of(id), ""));
        }
        a.save("Férias 01", layout, false);
        invalid(() -> a.save("Férias 01", layout, false));
        assert a.load("Férias 01").getButtons().equals(layout.getButtons());
        layout.setOpacity(.3f);
        a.save("Two", layout, false);
        assert a.load("Férias 01").getOpacity() == 1.25f;
        assert a.names().size() == 2 && b.names().isEmpty();
        a.save("Férias 01", layout, true);
        assert a.load("Férias 01").getOpacity() == .3f;
        for (String name : List.of("", " ", "../a", "..", "sub/f", "/evil", "sub\\f", ".hidden", "a\tb"))
            invalid(() -> a.save(name, layout, true));
        layout.getButtons().get(0).setActions(List.of(999));
        invalid(() -> TouchLayout.Companion.decode(layout.encode()));
        layout.getButtons().get(0).setActions(List.of(100,102));
        invalid(() -> TouchLayout.Companion.decode(layout.encode()));
    }

    private static void bindings() {
        var pad = PadBindings.INSTANCE;
        assert pad.getChoices().size() == Commands.INSTANCE.getIds().size() + 1;
        assert pad.getCodes().size() == 16 && new HashSet<>(pad.getCodes()).size() == 16;
        for (int i = 0; i < 16; i++) {
            for (int j = 0; j < pad.getChoices().size(); j++) {
                pad.bind(i, j);
                assert pad.action(pad.getCodes().get(i)) == pad.getChoices().get(j);
            }
        }
        pad.reset();
        assert pad.action(107) == Commands.PAUSE;
        var values = Map.of("exn", 2, "exm0", 48, "exd1", 13, "pad4", 104, "padpause", 106);
        var prefs = (SharedPreferences) Proxy.newProxyInstance(CheckControls.class.getClassLoader(),
            new Class[]{SharedPreferences.class}, (obj, method, args) -> {
                if (method.getName().equals("contains")) return values.containsKey(args[0]);
                return values.containsKey(args[0]) ? values.get(args[0]) : args[1];
            });
        var old = TouchLayout.Companion.fromLegacy(prefs);
        assert old.getButtons().get(8).getActions().equals(List.of(4,5));
        assert old.getButtons().get(9).getActions().equals(List.of(113));
        pad.load(prefs);
        assert pad.action(104) == 4 && pad.action(106) == 12 && pad.action(109) == Commands.OFF;
    }

    public static void main(String[] args) throws Exception {
        if (!CheckControls.class.desiredAssertionStatus()) throw new IllegalStateException("Run with -ea");
        var root = Files.createTempDirectory("mugena-layout");
        try {
            presets(root);
            bindings();
        } finally {
            try (var paths = Files.walk(root)) {
                for (var p : paths.sorted(java.util.Comparator.reverseOrder()).toList()) Files.delete(p);
            }
        }
        System.out.println("OK touch layouts, presets, P17 migration and pad commands");
    }
}
