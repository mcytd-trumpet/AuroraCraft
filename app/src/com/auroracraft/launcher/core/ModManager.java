package com.auroracraft.launcher.core;

import android.content.Context;

import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.File;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.util.ArrayList;
import java.util.Enumeration;
import java.util.List;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/** Reads Fabric metadata from mod jars and prepares the instance layout. */
public final class ModManager {
    public static final String INSTANCE_ID = "26.3-fabric";

    public static class Mod {
        public String id = "unknown";
        public String name = "未知模组";
        public String version = "?";
        public String description = "";
        public String minecraft = "";
        public String loader = "";
        public boolean fabric;
        public String file = "";
    }

    private ModManager() {}

    public static File instanceDir(Context c) {
        return new File(new File(c.getFilesDir(), "instances"), INSTANCE_ID);
    }

    public static File modsDir(Context c) {
        return new File(instanceDir(c), "mods");
    }

    public static void ensureInstance(Context c) {
        File mods = modsDir(c);
        if (!mods.exists()) mods.mkdirs();
        File readme = new File(mods, "README.txt");
        if (!readme.exists()) {
            try {
                java.io.FileWriter w = new java.io.FileWriter(readme);
                w.write("把 Fabric 模组 (.jar) 放到这个目录，然后在启动器里点“扫描”。\n"
                        + "AuroraCraft 读取 fabric.mod.json 元数据，并校验与 26.3 的兼容性。\n");
                w.close();
            } catch (Exception ignored) {
            }
        }
    }

    public static List<Mod> scan(Context c) {
        ensureInstance(c);
        List<Mod> out = new ArrayList<>();
        File[] files = modsDir(c).listFiles();
        if (files == null) return out;
        for (File f : files) {
            String n = f.getName().toLowerCase();
            if (!n.endsWith(".jar") && !n.endsWith(".zip")) continue;
            Mod m = read(f);
            if (m != null) out.add(m);
        }
        return out;
    }

    private static Mod read(File f) {
        ZipFile zip = null;
        try {
            zip = new ZipFile(f);
            ZipEntry entry = zip.getEntry("fabric.mod.json");
            if (entry == null) return null;
            InputStream in = zip.getInputStream(entry);
            BufferedReader r = new BufferedReader(new InputStreamReader(in, "UTF-8"));
            StringBuilder sb = new StringBuilder();
            String line;
            while ((line = r.readLine()) != null) sb.append(line).append('\n');
            r.close();
            JSONObject json = new JSONObject(sb.toString());
            Mod m = new Mod();
            m.id = json.optString("id", f.getName());
            m.name = json.optString("name", m.id);
            m.version = json.optString("version", "?");
            m.description = json.optString("description", "");
            m.fabric = true;
            m.file = f.getName();
            JSONObject depends = json.optJSONObject("depends");
            if (depends != null) {
                m.minecraft = depends.optString("minecraft", "");
                m.loader = depends.optString("fabricloader", "");
            }
            return m;
        } catch (Exception e) {
            return null;
        } finally {
            if (zip != null) {
                try {
                    zip.close();
                } catch (Exception ignored) {
                }
            }
        }
    }

    /** Best-effort JDK 25 discovery for the optional Java runtime bridge. */
    public static File findJdk(Context c) {
        List<File> roots = new ArrayList<>();
        String saved = new Prefs(c).jdkPath();
        if (!saved.isEmpty()) roots.add(new File(saved));
        roots.add(new File(c.getFilesDir(), "jdk"));
        File ext = c.getExternalFilesDir(null);
        if (ext != null) roots.add(new File(ext, "jdk"));
        roots.add(new File("/storage/emulated/0/jdk"));
        for (File root : roots) {
            File hit = search(root, 0);
            if (hit != null) return hit;
        }
        return null;
    }

    private static File search(File dir, int depth) {
        if (dir == null || depth > 4 || !dir.isDirectory()) return null;
        File java = new File(dir, "bin/java");
        if (java.isFile()) return dir;
        File[] kids = dir.listFiles();
        if (kids == null) return null;
        for (File k : kids) {
            File hit = search(k, depth + 1);
            if (hit != null) return hit;
        }
        return null;
    }

    public static String javaVersionLabel(File jdk) {
        if (jdk == null) return "未检测到";
        return jdk.getName().isEmpty() ? jdk.getAbsolutePath() : jdk.getName();
    }
}
