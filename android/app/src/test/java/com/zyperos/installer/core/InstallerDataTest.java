package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import org.junit.Test;

/**
 * The app's data reads, and says what the repository says: the handhelds in config/handhelds'
 * order, the released ones config/devices', each board's value one the card has an overlay for.
 * make check-installer-data holds the file to tools/installer-data.py, and the desktop's cargo
 * tests hold it to their tables.
 */
public class InstallerDataTest {
    private static List<String> ids(String text) {
        List<String> out = new ArrayList<>();
        for (String l : text.split("\n")) {
            String t = l.split("#", 2)[0].trim();
            if (!t.isEmpty()) out.add(t);
        }
        return out;
    }

    @Test
    public void theHandheldsAreTheRepositorys() throws Exception {
        InstallerData d = Repo.data();
        List<String> order = ids(Repo.text("config/handhelds"));
        List<String> released = ids(Repo.text("config/devices"));
        assertEquals(order.size(), d.handhelds.size());
        Set<String> labels = new HashSet<>();
        for (int i = 0; i < order.size(); i++) {
            InstallerData.Handheld h = d.handhelds.get(i);
            assertEquals(order.get(i), h.id);
            assertEquals(h.id, released.contains(h.id), h.released);
            assertTrue(h.id, labels.add(h.bootLabel));
            assertEquals(h.id, h.brickSystem ? 128 * 1024 : 32 * 1024, h.updateSkip);
            assertEquals(h, d.byBootLabel(h.bootLabel));
        }
        assertEquals(2, d.updateThrough);
        assertNull(d.byBootLabel("ZYPEROS"));
        assertEquals("ZyperOS", d.flashDriveVendor);
        assertEquals("SHA256SUMS", d.sumsName);
    }

    @Test
    public void eachBoardHasAPanelOrACloneTheCardHas() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        assertEquals("not-sure", r.boards.get(0).id);
        assertNull(r.boards.get(0).value());
        Set<String> ids = new HashSet<>();
        for (InstallerData.Board b : r.boards.subList(1, r.boards.size())) {
            assertTrue(b.id, ids.add(b.id));
            assertNotNull(b.id, b.value());
            assertTrue(b.id, r.known(b.value()));
            assertEquals(b.id, "clone".equals(b.group), b.clone != null);
            assertFalse(b.id, b.tested && b.clone == null);
        }
        for (String c : r.clones) assertFalse(c, r.panels.contains(c));
        assertTrue(r.panels.contains(r.defaultPanel));
        assertEquals("v2p1", r.board("v2p1").value());
        assertEquals("4v22", r.board("v22").value());
    }
}
