package io.github.jason3x.zyperflasher;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Calendar;
import java.util.List;
import java.util.Map;
import java.util.regex.Pattern;

/**
 * Modifie un fichier texte de la partition de démarrage (FAT16 / FAT32) <b>directement dans le fichier image</b>,
 * avant l'écriture sur la carte. La carte n'a donc jamais besoin d'être montée par Android
 * (c'est ce que fait ZyperOS Installer sur PC : il écrit la ligne zy_panel= pendant le flash).
 *
 * <p>Principe : on retrouve la première partition (MBR ou GPT), on lit le fichier à la racine, on change une ligne
 * CLE=VALEUR, puis on réécrit le contenu dans les clusters déjà alloués au fichier et on met à jour sa taille.
 * Aucune allocation, aucune modification de la table FAT : si le nouveau contenu ne tient pas dans les clusters
 * du fichier, on refuse et l'image reste intacte.</p>
 */
public final class ImageBootEditor {
    private ImageBootEditor() {}

    public static final class EditException extends IOException {
        public EditException(String m) { super(m); }
    }

    /** Remplace (ou ajoute) CLE=VALEUR dans [fileName] à la racine de la partition de démarrage de l'image. */
    public static String setKey(File image, String fileName, String key, String value) throws IOException {
        try (RandomAccessFile f = new RandomAccessFile(image, "rw")) {
            Fat fat = Fat.open(f);
            Fat.Entry e = fat.findRootFile(fileName);
            if (e == null) throw new EditException("not found: " + fileName);

            byte[] original = fat.readChain(e.firstCluster, e.size);
            byte[] patched = patchText(new String(original, StandardCharsets.UTF_8), key, value)
                    .getBytes(StandardCharsets.UTF_8);

            List<Long> chain = fat.chain(e.firstCluster);
            long capacity = (long) chain.size() * fat.clusterBytes;
            if (patched.length > capacity) {
                throw new EditException("file too small to hold the change (" + patched.length + " > " + capacity + ")");
            }
            // contenu + remplissage par des zéros jusqu'à la fin des clusters du fichier
            byte[] block = new byte[(int) capacity];
            System.arraycopy(patched, 0, block, 0, patched.length);
            int off = 0;
            for (long cl : chain) {
                f.seek(fat.clusterOffset(cl));
                f.write(block, off, fat.clusterBytes);
                off += fat.clusterBytes;
            }
            // taille dans l'entrée de répertoire
            f.seek(e.entryOffset + 28);
            f.write(le32(patched.length));
            return key + "=" + value;
        }
    }

    /**
     * Ajoute des fichiers dans le dossier [folder] (créé s'il manque) à la racine de la partition de démarrage
     * de l'image, avant l'écriture sur la carte. FAT16 uniquement (c'est le format des partitions ZyperOS) :
     * sinon on refuse et l'image reste intacte. Les noms longs (LFN) sont écrits ; un fichier qui existe déjà
     * dans le dossier est laissé tel quel. Retourne le nombre de fichiers ajoutés.
     */
    public static int addFiles(File image, String folder, Map<String, byte[]> files) throws IOException {
        try (RandomAccessFile f = new RandomAccessFile(image, "rw")) {
            Fat fat = Fat.open(f);
            if (fat.fat32) throw new EditException("FAT32 is not supported for adding files");
            return fat.addFiles(folder, files);
        }
    }

    /** Même logique que BootPatcher.setKey (côté carte montée) : ligne active, sinon sous l'exemple commenté, sinon fin. */
    static String patchText(String original, String key, String value) {
        String nl = original.contains("\r\n") ? "\r\n" : "\n";
        List<String> lines = new ArrayList<>();
        if (!original.isEmpty()) {
            for (String l : original.split(Pattern.quote(nl), -1)) lines.add(l);
        }
        String newLine = key + "=" + value;
        Pattern active = Pattern.compile("^\\s*" + Pattern.quote(key) + "\\s*=");
        boolean replaced = false;
        for (int i = 0; i < lines.size(); i++) {
            if (active.matcher(lines.get(i)).find()) {
                lines.set(i, newLine);
                replaced = true;
            }
        }
        if (!replaced) {
            Pattern commented = Pattern.compile("^\\s*#\\s*" + Pattern.quote(key) + "\\s*=");
            int at = -1;
            for (int i = 0; i < lines.size(); i++) if (commented.matcher(lines.get(i)).find()) at = i;
            if (at >= 0) lines.add(at + 1, newLine);
            else if (!lines.isEmpty() && lines.get(lines.size() - 1).isEmpty()) lines.add(lines.size() - 1, newLine);
            else lines.add(newLine);
        }
        String out = String.join(nl, lines);
        if (!out.endsWith(nl)) out += nl;
        return out;
    }

    private static byte[] le32(int v) {
        return new byte[]{(byte) v, (byte) (v >>> 8), (byte) (v >>> 16), (byte) (v >>> 24)};
    }

    // ------------------------------------------------------------------------------------------

    /**
     * Fin (en octets, exclue) de la première partition, lue dans les [head] premiers octets de l'image
     * (au moins 64 Kio : MBR + table GPT). Sert à savoir combien d'octets du début de l'image
     * il faut garder en clair pour y écrire sans rien décompresser d'autre.
     */
    public static long firstPartitionEnd(byte[] head) throws EditException {
        if (head.length < 1024 || (head[510] & 0xff) != 0x55 || (head[511] & 0xff) != 0xAA) throw new EditException("no partition table");
        if ((head[446 + 4] & 0xff) == 0xEE) {
            if (!"EFI PART".equals(new String(head, 512, 8, StandardCharsets.US_ASCII))) throw new EditException("bad GPT");
            long entriesLba = u64(head, 512 + 72);
            int entrySize = (int) u32(head, 512 + 84);
            long at = entriesLba * 512;
            if (entrySize < 48 || at + entrySize > head.length) throw new EditException("GPT entries out of range");
            long first = u64(head, (int) at + 32), last = u64(head, (int) at + 40);
            if (first == 0 || last < first) throw new EditException("empty GPT");
            return (last + 1) * 512;
        }
        for (int i = 0; i < 4; i++) {
            int o = 446 + 16 * i;
            if ((head[o + 4] & 0xff) != 0 && u32(head, o + 8) != 0) return (u32(head, o + 8) + u32(head, o + 12)) * 512;
        }
        throw new EditException("no partition");
    }

    private static final class Fat {
        final RandomAccessFile f;
        long partStart;       // octets
        int bps, spc, clusterBytes;
        long fatStart, rootStart, dataStart;
        int rootEntries;
        long rootCluster;     // FAT32
        long clusterCount;
        boolean fat32;
        int nfats, reservedSectors;
        long fatSectors;

        Fat(RandomAccessFile f) { this.f = f; }

        static final class Entry {
            long firstCluster; long size; long entryOffset;
        }

        static Fat open(RandomAccessFile f) throws IOException {
            Fat t = new Fat(f);
            t.partStart = firstPartitionStart(f);
            byte[] b = new byte[512];
            f.seek(t.partStart);
            f.readFully(b);
            if ((b[510] & 0xff) != 0x55 || (b[511] & 0xff) != 0xAA) throw new EditException("no FAT boot sector");
            t.bps = u16(b, 11);
            t.spc = b[13] & 0xff;
            int reserved = u16(b, 14);
            int nfats = b[16] & 0xff;
            t.rootEntries = u16(b, 17);
            long total = u16(b, 19) != 0 ? u16(b, 19) : u32(b, 32);
            long fatSize = u16(b, 22) != 0 ? u16(b, 22) : u32(b, 36);
            if (t.bps < 512 || Integer.bitCount(t.bps) != 1 || t.spc == 0 || nfats == 0 || fatSize == 0) {
                throw new EditException("unsupported FAT layout");
            }
            t.nfats = nfats;
            t.reservedSectors = reserved;
            t.fatSectors = fatSize;
            t.clusterBytes = t.bps * t.spc;
            t.fatStart = t.partStart + (long) reserved * t.bps;
            long rootSectors = ((long) t.rootEntries * 32 + t.bps - 1) / t.bps;
            long firstData = reserved + nfats * fatSize + rootSectors;
            t.clusterCount = (total - firstData) / t.spc;
            t.fat32 = t.rootEntries == 0;
            if (t.clusterCount < 4085) throw new EditException("FAT12 not supported");
            t.rootStart = t.partStart + (reserved + nfats * fatSize) * t.bps;
            t.dataStart = t.partStart + firstData * t.bps;
            t.rootCluster = t.fat32 ? u32(b, 44) : 0;
            return t;
        }

        /** Début (en octets) de la première partition, MBR ou GPT, secteurs de 512 octets. */
        static long firstPartitionStart(RandomAccessFile f) throws IOException {
            byte[] mbr = new byte[512];
            f.seek(0);
            f.readFully(mbr);
            if ((mbr[510] & 0xff) != 0x55 || (mbr[511] & 0xff) != 0xAA) throw new EditException("no partition table");
            if ((mbr[446 + 4] & 0xff) == 0xEE) { // GPT protectif
                byte[] h = new byte[512];
                f.seek(512);
                f.readFully(h);
                if (!"EFI PART".equals(new String(h, 0, 8, StandardCharsets.US_ASCII))) throw new EditException("bad GPT");
                long entriesLba = u64(h, 72);
                int entrySize = (int) u32(h, 84);
                byte[] e = new byte[entrySize];
                f.seek(entriesLba * 512);
                f.readFully(e);
                long first = u64(e, 32);
                if (first == 0) throw new EditException("empty GPT");
                return first * 512;
            }
            for (int i = 0; i < 4; i++) {
                int o = 446 + 16 * i;
                if ((mbr[o + 4] & 0xff) != 0 && u32(mbr, o + 8) != 0) return u32(mbr, o + 8) * 512;
            }
            throw new EditException("no partition");
        }

        long clusterOffset(long cl) { return dataStart + (cl - 2) * clusterBytes; }

        long next(long cl) throws IOException {
            if (fat32) {
                f.seek(fatStart + cl * 4);
                byte[] b = new byte[4];
                f.readFully(b);
                return u32(b, 0) & 0x0FFFFFFFL;
            }
            if (fatBytes != null) return fatGet(cl);
            f.seek(fatStart + cl * 2);
            byte[] b = new byte[2];
            f.readFully(b);
            return u16(b, 0);
        }

        boolean isEnd(long v) { return fat32 ? v >= 0x0FFFFFF8L : v >= 0xFFF8; }

        List<Long> chain(long first) throws IOException {
            List<Long> out = new ArrayList<>();
            long cl = first;
            while (cl >= 2 && cl < clusterCount + 2 && out.size() <= clusterCount) {
                out.add(cl);
                long n = next(cl);
                if (isEnd(n)) return out;
                cl = n;
            }
            throw new EditException("broken cluster chain");
        }

        byte[] readChain(long first, long size) throws IOException {
            byte[] out = new byte[(int) size];
            int pos = 0;
            for (long cl : chain(first)) {
                if (pos >= size) break;
                int n = (int) Math.min(clusterBytes, size - pos);
                f.seek(clusterOffset(cl));
                f.readFully(out, pos, n);
                pos += n;
            }
            return out;
        }


        // ------------------------------------------------------------------------------------
        // Écriture (FAT16) : allocation de clusters, dossiers, noms longs
        // ------------------------------------------------------------------------------------

        private byte[] fatBytes;      // copie en mémoire de la FAT, réécrite à la fin
        private boolean fatDirty;

        private void loadFat() throws IOException {
            if (fatBytes != null) return;
            fatBytes = new byte[(int) (fatSectors * bps)];
            f.seek(fatStart);
            f.readFully(fatBytes);
        }

        private int fatGet(long cl) { return u16(fatBytes, (int) cl * 2); }

        private void fatSet(long cl, int v) {
            fatBytes[(int) cl * 2] = (byte) v;
            fatBytes[(int) cl * 2 + 1] = (byte) (v >>> 8);
            fatDirty = true;
        }

        private void flushFat() throws IOException {
            if (!fatDirty) return;
            for (int i = 0; i < nfats; i++) {
                f.seek(fatStart + (long) i * fatSectors * bps);
                f.write(fatBytes);
            }
            fatDirty = false;
        }

        private long allocChain(int n) throws IOException {
            long[] c = allocClusters(n);
            return c.length == 0 ? 0 : c[0];
        }

        /** Alloue [n] clusters (premier libre), les chaîne et marque la fin. */
        private long[] allocClusters(int n) throws IOException {
            if (n <= 0) return new long[0];
            long[] got = new long[n];
            int found = 0;
            for (long cl = 2; cl < clusterCount + 2 && found < n; cl++) {
                if (fatGet(cl) == 0) got[found++] = cl;
            }
            if (found < n) throw new EditException("not enough free space in the boot partition");
            for (int i = 0; i < n; i++) fatSet(got[i], i + 1 < n ? (int) got[i + 1] : 0xFFFF);
            return got;
        }

        private void zeroCluster(long cl) throws IOException {
            f.seek(clusterOffset(cl));
            f.write(new byte[clusterBytes]);
        }

        /** Un répertoire = racine FAT16 (zone fixe) ou chaîne de clusters. */
        private final class Dir {
            final boolean isRoot;
            final List<Long> chain = new ArrayList<>();

            Dir(boolean isRoot, long first) throws IOException {
                this.isRoot = isRoot;
                if (!isRoot) chain.addAll(Fat.this.chain(first));
            }

            int capacity() { return isRoot ? rootEntries : chain.size() * (clusterBytes / 32); }

            long offset(int idx) {
                if (isRoot) return rootStart + (long) idx * 32;
                int per = clusterBytes / 32;
                return clusterOffset(chain.get(idx / per)) + (long) (idx % per) * 32;
            }

            byte[] read() throws IOException {
                byte[] d = new byte[capacity() * 32];
                for (int i = 0; i < capacity(); i += isRoot ? capacity() : clusterBytes / 32) {
                    int n = isRoot ? d.length : clusterBytes;
                    f.seek(offset(i));
                    f.readFully(d, i * 32, n);
                    if (isRoot) break;
                }
                return d;
            }

            /** Ajoute un cluster au répertoire (impossible pour la racine FAT16). */
            boolean extend() throws IOException {
                if (isRoot) return false;
                long cl = allocChain(1);
                zeroCluster(cl);
                fatSet(chain.get(chain.size() - 1), (int) cl);
                chain.add(cl);
                return true;
            }
        }

        /** Index de la première série de [count] entrées libres consécutives, en agrandissant si besoin. */
        private int findFreeSlots(Dir dir, int count) throws IOException {
            while (true) {
                byte[] d = dir.read();
                int run = 0, start = -1;
                int endMarker = -1;
                for (int i = 0; i < dir.capacity(); i++) {
                    int b0 = d[i * 32] & 0xff;
                    if (b0 == 0) { endMarker = i; break; }
                }
                // tout ce qui suit le marqueur de fin est libre ; avant lui, on cherche des entrées supprimées
                int limit = endMarker >= 0 ? endMarker : dir.capacity();
                for (int i = 0; i < limit; i++) {
                    if ((d[i * 32] & 0xff) == 0xE5) {
                        if (run == 0) start = i;
                        if (++run == count) return start;
                    } else {
                        run = 0;
                    }
                }
                int tail = dir.capacity() - limit;
                if (endMarker >= 0 && tail >= count) return limit;
                if (endMarker < 0 && tail >= count) return limit;
                if (!dir.extend()) throw new EditException("directory full");
            }
        }

        private static byte[] shortNameBytes(String base, String ext) {
            byte[] n = new byte[11];
            java.util.Arrays.fill(n, (byte) ' ');
            for (int i = 0; i < Math.min(8, base.length()); i++) n[i] = (byte) base.charAt(i);
            for (int i = 0; i < Math.min(3, ext.length()); i++) n[8 + i] = (byte) ext.charAt(i);
            return n;
        }

        private static byte lfnChecksum(byte[] n) {
            int sum = 0;
            for (int i = 0; i < 11; i++) sum = (((sum & 1) << 7) + (sum >> 1) + (n[i] & 0xff)) & 0xff;
            return (byte) sum;
        }

        private static void checkLongName(String name) throws IOException {
            if (name.isEmpty() || name.length() > 255 || name.endsWith(".") || name.endsWith(" ")) {
                throw new EditException("invalid file name: " + name);
            }
            for (char c : name.toCharArray()) {
                if (c < 0x20 || "\"*/:<>?\\|".indexOf(c) >= 0) throw new EditException("invalid file name: " + name);
            }
        }

        private static int dosTime(Calendar c) {
            return (c.get(Calendar.HOUR_OF_DAY) << 11) | (c.get(Calendar.MINUTE) << 5) | (c.get(Calendar.SECOND) / 2);
        }

        private static int dosDate(Calendar c) {
            return ((c.get(Calendar.YEAR) - 1980) << 9) | ((c.get(Calendar.MONTH) + 1) << 5) | c.get(Calendar.DAY_OF_MONTH);
        }

        private static void put16(byte[] b, int o, int v) { b[o] = (byte) v; b[o + 1] = (byte) (v >>> 8); }
        private static void put32(byte[] b, int o, long v) {
            b[o] = (byte) v; b[o + 1] = (byte) (v >>> 8); b[o + 2] = (byte) (v >>> 16); b[o + 3] = (byte) (v >>> 24);
        }

        /** Noms (longs ou courts) déjà présents dans un répertoire, en minuscules. */
        private java.util.Set<String> names(byte[] d, java.util.Set<String> shorts) {
            java.util.Set<String> out = new java.util.HashSet<>();
            StringBuilder lfn = new StringBuilder();
            for (int i = 0; i + 32 <= d.length; i += 32) {
                int b0 = d[i] & 0xff;
                if (b0 == 0) break;
                if (b0 == 0xE5) { lfn.setLength(0); continue; }
                int attr = d[i + 11] & 0xff;
                if (attr == 0x0F) {
                    byte[] ch = new byte[26];
                    System.arraycopy(d, i + 1, ch, 0, 10);
                    System.arraycopy(d, i + 14, ch, 10, 12);
                    System.arraycopy(d, i + 28, ch, 22, 4);
                    String part = new String(ch, StandardCharsets.UTF_16LE);
                    int z = part.indexOf('\0');
                    if (z >= 0) part = part.substring(0, z);
                    lfn.insert(0, part);
                    continue;
                }
                shorts.add(new String(d, i, 11, StandardCharsets.US_ASCII));
                out.add((lfn.length() > 0 ? lfn.toString() : shortName(d, i)).toLowerCase(java.util.Locale.ROOT));
                lfn.setLength(0);
            }
            return out;
        }

        private void writeEntries(Dir dir, int index, List<byte[]> entries) throws IOException {
            for (int i = 0; i < entries.size(); i++) {
                f.seek(dir.offset(index + i));
                f.write(entries.get(i));
            }
        }

        private byte[] shortEntry(byte[] name11, int attr, long firstCluster, long size) {
            Calendar c = Calendar.getInstance();
            byte[] e = new byte[32];
            System.arraycopy(name11, 0, e, 0, 11);
            e[11] = (byte) attr;
            put16(e, 14, dosTime(c)); put16(e, 16, dosDate(c));   // création
            put16(e, 18, dosDate(c));                            // dernier accès
            put16(e, 22, dosTime(c)); put16(e, 24, dosDate(c));   // modification
            put16(e, 26, (int) firstCluster);
            put32(e, 28, size);
            return e;
        }

        /** Entrées de nom long + entrée courte pour [longName]. */
        private List<byte[]> entriesFor(String longName, byte[] short11, int attr, long firstCluster, long size) {
            List<byte[]> out = new ArrayList<>();
            byte sum = lfnChecksum(short11);
            char[] chars = longName.toCharArray();
            int parts = (chars.length + 12) / 13;
            for (int p = parts; p >= 1; p--) {
                byte[] e = new byte[32];
                e[0] = (byte) (p == parts ? (p | 0x40) : p);
                e[11] = 0x0F;
                e[13] = sum;
                int[] offs = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
                for (int k = 0; k < 13; k++) {
                    int idx = (p - 1) * 13 + k;
                    int v = idx < chars.length ? chars[idx] : (idx == chars.length ? 0x0000 : 0xFFFF);
                    put16(e, offs[k], v);
                }
                out.add(e);
            }
            out.add(shortEntry(short11, attr, firstCluster, size));
            return out;
        }

        int addFiles(String folder, Map<String, byte[]> files) throws IOException {
            loadFat();
            checkLongName(folder);
            for (String n : files.keySet()) checkLongName(n);

            // 1. dossier à la racine (créé si besoin)
            Dir root = new Dir(true, 0);
            java.util.Set<String> rootShorts = new java.util.HashSet<>();
            byte[] rootData = root.read();
            long folderCluster = -1;
            {
                StringBuilder lfn = new StringBuilder();
                for (int i = 0; i + 32 <= rootData.length; i += 32) {
                    int b0 = rootData[i] & 0xff;
                    if (b0 == 0) break;
                    if (b0 == 0xE5) { lfn.setLength(0); continue; }
                    int attr = rootData[i + 11] & 0xff;
                    if (attr == 0x0F) {
                        byte[] ch = new byte[26];
                        System.arraycopy(rootData, i + 1, ch, 0, 10);
                        System.arraycopy(rootData, i + 14, ch, 10, 12);
                        System.arraycopy(rootData, i + 28, ch, 22, 4);
                        String part = new String(ch, StandardCharsets.UTF_16LE);
                        int z = part.indexOf('\0');
                        if (z >= 0) part = part.substring(0, z);
                        lfn.insert(0, part);
                        continue;
                    }
                    rootShorts.add(new String(rootData, i, 11, StandardCharsets.US_ASCII));
                    String nm = lfn.length() > 0 ? lfn.toString() : shortName(rootData, i);
                    lfn.setLength(0);
                    if ((attr & 0x10) != 0 && nm.equalsIgnoreCase(folder)) {
                        folderCluster = u16(rootData, i + 26);
                    }
                }
            }
            if (folderCluster < 0) {
                long cl = allocChain(1);
                zeroCluster(cl);
                // « . » et « .. » (.. = 0 pour la racine)
                byte[] dot = shortEntry(shortNameBytes(".", ""), 0x10, cl, 0);
                byte[] dotdot = shortEntry(shortNameBytes("..", ""), 0x10, 0, 0);
                f.seek(clusterOffset(cl));
                f.write(dot);
                f.write(dotdot);
                byte[] short11 = uniqueShort(rootShorts, folder.toUpperCase(java.util.Locale.ROOT), "", true);
                int need = (folder.length() + 12) / 13 + 1;
                int at = findFreeSlots(root, need);
                writeEntries(root, at, entriesFor(folder, short11, 0x10, cl, 0));
                folderCluster = cl;
            }

            // 2. fichiers dans le dossier
            Dir dir = new Dir(false, folderCluster);
            java.util.Set<String> shorts = new java.util.HashSet<>();
            java.util.Set<String> present = names(dir.read(), shorts);
            int added = 0;
            for (Map.Entry<String, byte[]> e : files.entrySet()) {
                String name = e.getKey();
                byte[] data = e.getValue();
                if (present.contains(name.toLowerCase(java.util.Locale.ROOT))) continue;

                // données : clusters alloués, puis écrits un par un
                int ndata = (data.length + clusterBytes - 1) / clusterBytes;
                long[] cls = allocClusters(ndata);
                for (int i = 0; i < ndata; i++) {
                    byte[] block = new byte[clusterBytes];
                    int n = Math.min(clusterBytes, data.length - i * clusterBytes);
                    System.arraycopy(data, i * clusterBytes, block, 0, n);
                    f.seek(clusterOffset(cls[i]));
                    f.write(block);
                }
                // entrée(s) de répertoire
                byte[] short11 = uniqueShort(shorts, name.toUpperCase(java.util.Locale.ROOT), "", false);
                int need = (name.length() + 12) / 13 + 1;
                int at = findFreeSlots(dir, need);
                writeEntries(dir, at, entriesFor(name, short11, 0x20, ndata > 0 ? cls[0] : 0, data.length));
                added++;
            }
            flushFat();
            return added;
        }

        private byte[] uniqueShort(java.util.Set<String> taken, String longName, String unused, boolean isDir) {
            String base = longName.replaceAll("[^A-Z0-9]", "");
            String ext = "";
            int dot = longName.lastIndexOf('.');
            if (!isDir && dot > 0) {
                ext = longName.substring(dot + 1).replaceAll("[^A-Z0-9]", "");
                base = longName.substring(0, dot).replaceAll("[^A-Z0-9]", "");
            }
            if (base.isEmpty()) base = "FILE";
            for (int n = 1; n < 1000000; n++) {
                String tail = "~" + n;
                String b = base.substring(0, Math.min(base.length(), 8 - tail.length())) + tail;
                byte[] cand = shortNameBytes(b, ext);
                String key = new String(cand, StandardCharsets.US_ASCII);
                if (taken.add(key)) return cand;
            }
            throw new IllegalStateException("no short name");
        }

        private byte[] readRootDir() throws IOException {
            if (!fat32) {
                byte[] d = new byte[rootEntries * 32];
                f.seek(rootStart);
                f.readFully(d);
                return d;
            }
            List<Long> ch = chain(rootCluster);
            byte[] d = new byte[ch.size() * clusterBytes];
            int p = 0;
            for (long cl : ch) {
                f.seek(clusterOffset(cl));
                f.readFully(d, p, clusterBytes);
                p += clusterBytes;
            }
            return d;
        }

        private long rootEntryOffset(int index) throws IOException {
            if (!fat32) return rootStart + (long) index * 32;
            List<Long> ch = chain(rootCluster);
            int perCluster = clusterBytes / 32;
            return clusterOffset(ch.get(index / perCluster)) + (long) (index % perCluster) * 32;
        }

        Entry findRootFile(String name) throws IOException {
            byte[] d = readRootDir();
            StringBuilder lfn = new StringBuilder();
            for (int i = 0; i + 32 <= d.length; i += 32) {
                int first = d[i] & 0xff;
                if (first == 0) break;
                if (first == 0xE5) { lfn.setLength(0); continue; }
                int attr = d[i + 11] & 0xff;
                if (attr == 0x0F) {
                    byte[] chars = new byte[26];
                    System.arraycopy(d, i + 1, chars, 0, 10);
                    System.arraycopy(d, i + 14, chars, 10, 12);
                    System.arraycopy(d, i + 28, chars, 22, 4);
                    String part = new String(chars, StandardCharsets.UTF_16LE);
                    int z = part.indexOf('\0');
                    if (z >= 0) part = part.substring(0, z);
                    lfn.insert(0, part);
                    continue;
                }
                boolean isFile = (attr & 0x18) == 0; // ni dossier ni label de volume
                String shortName = shortName(d, i);
                String long_ = lfn.toString();
                lfn.setLength(0);
                if (!isFile) continue;
                if (name.equalsIgnoreCase(long_) || name.equalsIgnoreCase(shortName)) {
                    Entry e = new Entry();
                    e.firstCluster = u16(d, i + 26) | ((fat32 ? (long) u16(d, i + 20) : 0L) << 16);
                    e.size = u32(d, i + 28);
                    e.entryOffset = rootEntryOffset(i / 32);
                    return e;
                }
            }
            return null;
        }

        private static String shortName(byte[] d, int i) {
            String base = new String(d, i, 8, StandardCharsets.US_ASCII).trim();
            String ext = new String(d, i + 8, 3, StandardCharsets.US_ASCII).trim();
            return ext.isEmpty() ? base : base + "." + ext;
        }
    }

    private static int u16(byte[] b, int o) { return (b[o] & 0xff) | ((b[o + 1] & 0xff) << 8); }
    private static long u32(byte[] b, int o) {
        return (b[o] & 0xffL) | ((b[o + 1] & 0xffL) << 8) | ((b[o + 2] & 0xffL) << 16) | ((b[o + 3] & 0xffL) << 24);
    }
    private static long u64(byte[] b, int o) { return u32(b, o) | (u32(b, o + 4) << 32); }
}
