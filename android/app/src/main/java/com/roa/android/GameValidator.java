package com.roa.android;

import android.content.Context;

import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.security.MessageDigest;

/**
 * Comprueba que en la carpeta elegida esta el juego y en la version que el port espera.
 * Solo lee y calcula hashes: no copia nada. La comparacion usa el SHA-256 que publica el proyecto para
 * la build de Steam 18481652 (Rivals of Aether 2.1.9.1); con otra build avisa de que no esta probada.
 * No contiene texto de interfaz: la Activity llama a Result.describe(ctx) y sale en el idioma activo.
 */
public final class GameValidator {
    public static final long EXE_SIZE = 100625408L;
    public static final String EXE_SHA256 = "920e149d3bb6acc0c2148e8814af0de2653952e95b4f03bd6b576adfff8d37d8";
    public static final long DATA_SIZE = 99038514L;
    public static final String DATA_SHA256 = "2d01e1db5d273aebe77d5067399c2b452a0bfab76d2099d92361c3cac3552751";
    /** ver GameFiles.REQUIRED: una sola lista para el validador, el inventario y las herramientas del PC */
    public static final String[] REQUIRED = GameFiles.REQUIRED;

    public static final int OK = 0, MISSING = 1, WRONG_VERSION = 2, IO = 3;

    /** Resultado sin texto fijo: el texto se compone en el idioma activo con describe(). */
    public static final class Result {
        public final int code;
        public final String missingFile;
        public final long[] sizes;      // {tamano real del exe, tamano esperado} si el exe no cuadra
        public final String exeSha;
        public final String detail;     // mensaje de la excepcion en IO
        Result(int code, String missingFile, long[] sizes, String exeSha, String detail) {
            this.code = code; this.missingFile = missingFile; this.sizes = sizes;
            this.exeSha = exeSha; this.detail = detail;
        }
        public boolean ok() { return code == OK; }

        public String describe(Context c) {
            switch (code) {
                case MISSING:
                    if (missingFile == null) return c.getString(R.string.val_no_folder);
                    return c.getString(R.string.val_missing, missingFile);
                case WRONG_VERSION:
                    if (sizes != null) return c.getString(R.string.val_wrong_size, sizes[0], sizes[1]);
                    if (detail != null) return detail; // ya viene traducido (val_wrong_exe / val_wrong_data)
                    return c.getString(R.string.val_wrong_data);
                case IO:
                    return c.getString(R.string.val_read_error, detail == null ? "" : detail);
                default:
                    return c.getString(R.string.val_ok);
            }
        }
    }

    private GameValidator() {}

    public static Result check(Context ctx, File dir) {
        if (dir == null || !dir.isDirectory())
            return new Result(MISSING, null, null, null, null);
        for (String n : REQUIRED) {
            if (!new File(dir, n).isFile())
                return new Result(MISSING, n, null, null, null);
        }
        File exe = new File(dir, "RivalsofAether.exe");
        try {
            if (exe.length() != EXE_SIZE) {
                return new Result(WRONG_VERSION, null, new long[]{exe.length(), EXE_SIZE}, null, null);
            }
            String sha = sha256(exe);
            if (!EXE_SHA256.equalsIgnoreCase(sha)) {
                return new Result(WRONG_VERSION, null, null, sha, ctx.getString(R.string.val_wrong_exe));
            }
            File data = new File(dir, "data.win");
            if (data.length() != DATA_SIZE) {
                return new Result(WRONG_VERSION, null, null, sha, ctx.getString(R.string.val_wrong_data));
            }
            return new Result(OK, null, null, sha, null);
        } catch (Exception e) {
            return new Result(IO, null, null, null, e.getMessage());
        }
    }

    public static String sha256(File f) throws Exception {
        MessageDigest md = MessageDigest.getInstance("SHA-256");
        try (InputStream in = new FileInputStream(f)) {
            byte[] b = new byte[1 << 20];
            int n;
            while ((n = in.read(b)) > 0) md.update(b, 0, n);
        }
        StringBuilder sb = new StringBuilder();
        for (byte x : md.digest()) sb.append(String.format(java.util.Locale.ROOT, "%02x", x));
        return sb.toString();
    }
}
