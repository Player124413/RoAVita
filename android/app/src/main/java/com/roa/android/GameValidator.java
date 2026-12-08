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
 */
public final class GameValidator {
    public static final long EXE_SIZE = 100625408L;
    public static final String EXE_SHA256 = "920e149d3bb6acc0c2148e8814af0de2653952e95b4f03bd6b576adfff8d37d8";
    public static final long DATA_SIZE = 99038514L;
    public static final String DATA_SHA256 = "2d01e1db5d273aebe77d5067399c2b452a0bfab76d2099d92361c3cac3552751";
    public static final String[] REQUIRED = {
            "RivalsofAether.exe", "data.win", "audiogroup1.dat", "audiogroup_default.dat"
    };

    public static final int OK = 0, MISSING = 1, WRONG_VERSION = 2, IO = 3;

    public static final class Result {
        public final int code;
        public final String message;
        public final String exeSha;
        Result(int code, String message, String exeSha) {
            this.code = code; this.message = message; this.exeSha = exeSha;
        }
        public boolean ok() { return code == OK; }
    }

    private GameValidator() {}

    public static Result check(Context ctx, File dir) {
        if (dir == null || !dir.isDirectory()) return new Result(MISSING, "La carpeta no existe", null);
        for (String n : REQUIRED) {
            if (!new File(dir, n).isFile())
                return new Result(MISSING, "Falta " + n, null);
        }
        File exe = new File(dir, "RivalsofAether.exe");
        try {
            if (exe.length() != EXE_SIZE) {
                return new Result(WRONG_VERSION,
                        "RivalsofAether.exe mide " + exe.length() + " bytes y la build probada " + EXE_SIZE
                                + ". Puede funcionar, pero no está probada.", null);
            }
            String sha = sha256(exe);
            if (!EXE_SHA256.equalsIgnoreCase(sha)) {
                return new Result(WRONG_VERSION,
                        "El ejecutable no es la build 18481652 (2.1.9.1). El port fija direcciones para esa "
                                + "versión: casi seguro fallará.", sha);
            }
            File data = new File(dir, "data.win");
            if (data.length() != DATA_SIZE) {
                return new Result(WRONG_VERSION, "data.win no es el de la build probada; los mods pueden "
                        + "cambiar tamaño y aun así funcionar.", sha);
            }
            return new Result(OK, "Juego verificado: Rivals of Aether 2.1.9.1 (build 18481652)", sha);
        } catch (Exception e) {
            return new Result(IO, "No se pudo leer: " + e.getMessage(), null);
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
        for (byte x : md.digest()) sb.append(String.format("%02x", x));
        return sb.toString();
    }
}
