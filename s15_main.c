/* ============================================================
 * StratOS Stage 1.5 — Unified CD & HDD Loader (Clean Rewrite)
 * Freestanding, polling, interrupts off.
 * ============================================================ */

#define VGA ((volatile unsigned short *)0xB8000)

#define A_RED  0x4F
#define A_GRN  0x2F
#define A_CYN  0x3F
#define A_YEL  0x6E

#define KERNEL_ENTRY   0x100000u
#define KERNEL_CAP     (2u * 1024u * 1024u) /* 2MB cap */

/* HDD Geometry Constants (Must match build.sh) */
#define HDD_KERN_LBA   4096u     /* Safe 2MB offset */
#define HDD_KERN_SECS  8192u     /* Blindly load 4MB (4096 * 512) */

static unsigned short CH_BASE  = 0x1F0;
static unsigned short CH_CTRL  = 0x3F6;
static unsigned char  CH_SLAVE = 0xA0;

#define P_DATA  (CH_BASE + 0)
#define P_FEAT  (CH_BASE + 1)
#define P_SECC  (CH_BASE + 2)
#define P_LBA0  (CH_BASE + 3)
#define P_LBA1  (CH_BASE + 4)
#define P_LBA2  (CH_BASE + 5)
#define P_DRV   (CH_BASE + 6)
#define P_CMD   (CH_BASE + 7)
#define P_ALT   (CH_CTRL)

#define POLL_LIMIT 4000000u

static unsigned char sec_pvd[2048];
static unsigned char sec_dir[2048];
static unsigned char last_st = 0;

/* ---------- port I/O ---------- */
static inline void outb(unsigned short p, unsigned char v) {
    __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(p));
}
static inline unsigned char inb(unsigned short p) {
    unsigned char r;
    __asm__ volatile("inb %1, %0" : "=a"(r) : "Nd"(p));
    return r;
}
static inline unsigned short inw(unsigned short p) {
    unsigned short r;
    __asm__ volatile("inw %1, %0" : "=a"(r) : "Nd"(p));
    return r;
}
static inline void outw(unsigned short p, unsigned short v) {
    __asm__ volatile("outw %0, %1" : : "a"(v), "Nd"(p));
}

/* ---------- text ---------- */
static void clear_rows(int start, int end) {
    for (int r = start; r <= end; r++) {
        for (int c = 0; c < 80; c++) {
            VGA[r * 80 + c] = 0x0720; /* space, light grey on black */
        }
    }
}

static void puts_at(int row, int col, const char *s, unsigned char attr) {
    int i = 0;
    while (s[i]) {
        VGA[row * 80 + col + i] = (unsigned short)((attr << 8) | (unsigned char)s[i]);
        i++;
    }
}
static void put_num(int row, int col, unsigned int v, unsigned char attr) {
    char tmp[12];
    int n = 0, i = 0;
    if (v == 0) { VGA[row*80+col] = (unsigned short)((attr<<8)|'0'); return; }
    while (v) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n > 0) {
        VGA[row*80+col+i] = (unsigned short)((attr<<8)|(unsigned char)tmp[--n]);
        i++;
    }
}
static void put_hex8(int row, int col, unsigned char v, unsigned char attr) {
    const char *h = "0123456789ABCDEF";
    VGA[row*80+col]   = (unsigned short)((attr<<8) | h[(v >> 4) & 0xF]);
    VGA[row*80+col+1] = (unsigned short)((attr<<8) | h[v & 0xF]);
}
static unsigned int rd32(const unsigned char *p) {
    return (unsigned int)p[0]
         | ((unsigned int)p[1] << 8)
         | ((unsigned int)p[2] << 16)
         | ((unsigned int)p[3] << 24);
}

/* ---------- ATA plumbing ---------- */
static void ata_delay(void) {
    (void)inb(P_ALT); (void)inb(P_ALT);
    (void)inb(P_ALT); (void)inb(P_ALT);
}
static unsigned char ata_status(void) { return inb(P_ALT); }

static void ata_reset(void) {
    unsigned int i;
    outb(P_ALT, 0x04);
    ata_delay(); ata_delay(); ata_delay(); ata_delay();
    outb(P_ALT, 0x00);
    ata_delay(); ata_delay(); ata_delay(); ata_delay();
    for (i = 0; i < POLL_LIMIT; i++) {
        last_st = ata_status();
        if (!(last_st & 0x80)) break;
    }
    ata_delay(); ata_delay();
}

static void probe_sig(unsigned short base, unsigned short ctrl,
                      unsigned char drv, unsigned char *lo, unsigned char *hi) {
    unsigned int i;
    CH_BASE = base; CH_CTRL = ctrl; CH_SLAVE = drv;
    outb(P_DRV, drv);
    ata_delay(); ata_delay();
    for (i = 0; i < POLL_LIMIT; i++) {
        last_st = ata_status();
        if (!(last_st & 0x80)) break;
    }
    ata_delay();
    *lo = inb(P_LBA1);
    *hi = inb(P_LBA2);
}

static int atapi_wait_drq(void) {
    unsigned int i;
    for (i = 0; i < POLL_LIMIT; i++) {
        last_st = ata_status();
        if (last_st == 0xFF) return -1;
        if (last_st & 0x80) continue;
        if (last_st & 0x01) return -2;
        if (last_st & 0x20) return -2;
        if (last_st & 0x08) return 0;
    }
    return -3;
}

/* Reads 512 bytes (ATA PIO - For HDD) */
static int ata_read28(unsigned int lba, unsigned char *dst) {
    unsigned int i;
    int r;

    outb(P_DRV, (unsigned char)(CH_SLAVE | 0x40 | ((lba >> 24) & 0x0F)));
    ata_delay(); ata_delay();
    for (i = 0; i < POLL_LIMIT; i++) {
        last_st = ata_status();
        if (last_st == 0xFF) return -1;
        if (!(last_st & 0x80)) break;
    }
    if (i >= POLL_LIMIT) return -2;

    outb(P_FEAT, 0x00);
    outb(P_SECC, 1);
    outb(P_LBA0, (unsigned char)(lba & 0xFF));
    outb(P_LBA1, (unsigned char)((lba >> 8) & 0xFF));
    outb(P_LBA2, (unsigned char)((lba >> 16) & 0xFF));
    
    for (i = 0; i < POLL_LIMIT; i++) {
        last_st = ata_status();
        if (!(last_st & 0x80) && (last_st & 0x40)) break;
    }

    outb(P_CMD, 0x20); /* READ SECTORS */
    ata_delay();

    r = atapi_wait_drq();
    if (r) return -10 + r;

    for (i = 0; i < 256; i++) {
        unsigned short w = inw(P_DATA);
        dst[i*2]   = (unsigned char)(w & 0xFF);
        dst[i*2+1] = (unsigned char)(w >> 8);
    }
    ata_delay();
    return 0;
}

/* Reads 2048 bytes (ATAPI PACKET - For CD-ROM) */
static int atapi_read_cd(unsigned int lba, unsigned char *dst) {
    unsigned char cdb[12];
    unsigned int i;
    int r;

    outb(P_DRV, CH_SLAVE);
    ata_delay(); ata_delay();
    for (i = 0; i < POLL_LIMIT; i++) {
        last_st = ata_status();
        if (last_st == 0xFF) return -1;
        if (!(last_st & 0x80)) break;
    }
    if (i >= POLL_LIMIT) return -2;

    outb(P_FEAT, 0x00);
    outb(P_SECC, 0x00);
    outb(P_LBA1, 0x00);
    outb(P_LBA2, 0x08);
    ata_delay();

    outb(P_CMD, 0xA0); /* PACKET */
    ata_delay();

    r = atapi_wait_drq();
    if (r) return -10 + r;

    for (r = 0; r < 12; r++) cdb[r] = 0;
    cdb[0] = 0x28; /* READ(10) */
    cdb[2] = (unsigned char)((lba >> 24) & 0xFF);
    cdb[3] = (unsigned char)((lba >> 16) & 0xFF);
    cdb[4] = (unsigned char)((lba >>  8) & 0xFF);
    cdb[5] = (unsigned char)( lba        & 0xFF);
    cdb[7] = 0x00;
    cdb[8] = 0x01; /* 1 sector */

    for (r = 0; r < 6; r++) {
        unsigned short w = (unsigned short)
            ((unsigned short)cdb[r*2] | ((unsigned short)cdb[r*2+1] << 8));
        outw(P_DATA, w);
    }
    ata_delay();

    r = atapi_wait_drq();
    if (r) return -20 + r;

    for (r = 0; r < 1024; r++) {
        unsigned short w = inw(P_DATA);
        dst[r*2]   = (unsigned char)(w & 0xFF);
        dst[r*2+1] = (unsigned char)(w >> 8);
    }
    ata_delay();
    return 0;
}

/* ---------- ISO9660 ---------- */
static int name_is_kernel(const unsigned char *n, unsigned char len) {
    if (len != 10 && len != 12) return 0;
    if (len == 12 && n[10] != ';') return 0;
    return n[0]=='K' && n[1]=='E' && n[2]=='R' && n[3]=='N' &&
           n[4]=='E' && n[5]=='L' && n[6]=='.' && n[7]=='B' &&
           n[8]=='I' && n[9]=='N';
}

static int iso_find_kernel(unsigned int *out_lba, unsigned int *out_size) {
    unsigned int root_lba, root_size, nsec, s, off;
    int r;

    r = atapi_read_cd(16, sec_pvd);
    if (r) return r;
    if (sec_pvd[0] != 0x01) return -30;
    if (sec_pvd[1] != 'C' || sec_pvd[2] != 'D' || sec_pvd[3] != '0' ||
        sec_pvd[4] != '0' || sec_pvd[5] != '1') return -31;

    root_lba  = rd32(&sec_pvd[158]);
    root_size = rd32(&sec_pvd[166]);
    if (root_size == 0) return -32;

    nsec = (root_size + 2047u) / 2048u;
    if (nsec > 64u) nsec = 64u;

    for (s = 0; s < nsec; s++) {
        r = atapi_read_cd(root_lba + s, sec_dir);
        if (r) return r;
        off = 0;
        while (off < 2048u) {
            unsigned char rec_len = sec_dir[off];
            unsigned char nam_len;
            if (rec_len == 0) break;
            if (off + rec_len > 2048u) break;
            nam_len = sec_dir[off + 32];
            if (nam_len > 1 && off + 33 + nam_len <= 2048u) {
                if (name_is_kernel(&sec_dir[off + 33], nam_len)) {
                    *out_lba  = rd32(&sec_dir[off + 2]);
                    *out_size = rd32(&sec_dir[off + 10]);
                    return 0;
                }
            }
            off += rec_len;
        }
    }
    return -34;
}

/* ---------- entry ---------- */
typedef void (*entry_fn)(void);

void s15_main(void) {
    unsigned int sum = 0, kern_lba = 0, kern_size = 0;
    unsigned int nsec, s;
    unsigned char lo, hi;
    unsigned char *dst;
    int i, r, slot, found_cd = -1, found_hdd = -1, is_cd = 0;

    static const unsigned short bases[4] = { 0x1F0, 0x1F0, 0x170, 0x170 };
    static const unsigned short ctrls[4] = { 0x3F6, 0x3F6, 0x376, 0x376 };
    static const unsigned char  drvs[4]  = { 0xA0,  0xB0,  0xA0,  0xB0  };
    static const char *labels[4] = {
        "pri master", "pri slave ", "sec master", "sec slave "
    };

    clear_rows(5, 20); /* Wipe the screen to prevent garbled fallback text */

    puts_at(5, 0, "C BRIDGE OK", A_RED);
    for (i = 1; i <= 10; i++) sum += i;
    puts_at(6, 0, "Arithmetic 1..10 = ", A_RED);
    put_num(6, 19, sum, A_RED);

    puts_at(8, 0, "ATA bus scan   unit        sig", A_CYN);
    CH_BASE = 0x1F0; CH_CTRL = 0x3F6; ata_reset();
    CH_BASE = 0x170; CH_CTRL = 0x376; ata_reset();

    for (slot = 0; slot < 4; slot++) {
        int is_cd_sig, is_ata_sig;
        probe_sig(bases[slot], ctrls[slot], drvs[slot], &lo, &hi);
        is_cd_sig = (lo == 0x14 && hi == 0xEB);
        is_ata_sig = (lo == 0x00 && hi == 0x00);
        
        puts_at(9 + slot, 0, labels[slot], A_CYN);
        put_hex8(9 + slot, 12, (unsigned char)(bases[slot] >> 8), A_CYN);
        put_hex8(9 + slot, 14, (unsigned char)(bases[slot] & 0xFF), A_CYN);
        put_hex8(9 + slot, 20, drvs[slot], A_CYN);
        put_hex8(9 + slot, 26, lo, is_cd_sig ? A_GRN : A_YEL);
        put_hex8(9 + slot, 29, hi, is_cd_sig ? A_GRN : A_YEL);
        
        if (is_cd_sig && found_cd < 0) found_cd = slot;
        if (is_ata_sig && found_hdd < 0) found_hdd = slot;
    }

    /* --- ATTEMPT 1: CD-ROM --- */
    if (found_cd >= 0) {
        CH_BASE = bases[found_cd]; CH_CTRL = ctrls[found_cd]; CH_SLAVE = drvs[found_cd];
        is_cd = 1;
        puts_at(14, 0, "CD-ROM detected, checking media...", A_CYN);
        
        r = iso_find_kernel(&kern_lba, &kern_size);
        if (r == 0) {
            puts_at(15, 0, "CD: KERNEL.BIN found.", A_GRN);
        } else {
            clear_rows(14, 16);
            puts_at(14, 0, "CD empty/invalid. Falling back to HDD...", A_YEL);
            is_cd = 0; 
        }
    }

    /* --- ATTEMPT 2: HARD DRIVE (Blind Load) --- */
    if (!is_cd && found_hdd >= 0) {
        CH_BASE = bases[found_hdd]; CH_CTRL = ctrls[found_hdd]; CH_SLAVE = drvs[found_hdd];
        is_cd = 0;
        kern_lba = HDD_KERN_LBA;
        kern_size = HDD_KERN_SECS * 512u;
        
        clear_rows(14, 16);
        puts_at(14, 0, "HDD detected. Loading 1MB from LBA 4096...", A_CYN);
    }

    if (!is_cd && found_hdd < 0) {
        puts_at(16, 0, "No bootable OS found on CD or HDD", A_RED);
        return;
    }

    /* --- LOAD LOOP --- */
    if (is_cd) {
        nsec = (kern_size + 2047u) / 2048u;
        for (s = 0; s < nsec; s++) {
            dst = (unsigned char *)(KERNEL_ENTRY + s * 2048u);
            if (atapi_read_cd(kern_lba + s, dst) != 0) {
                puts_at(16, 0, "CD LOAD FAIL", A_RED);
                return;
            }
        }
    } else {
        for (s = 0; s < HDD_KERN_SECS; s++) {
            dst = (unsigned char *)(KERNEL_ENTRY + s * 512u);
            if (ata_read28(kern_lba + s, dst) != 0) {
                puts_at(16, 0, "HDD LOAD FAIL at sector", A_RED);
                put_num(16, 24, s, A_YEL);
                return;
            }
        }
    }

    puts_at(16, 0, "Kernel loaded to 0x100000. Transferring control...", A_GRN);
    
    entry_fn kernel_entry = (entry_fn)KERNEL_ENTRY;
    kernel_entry();
    
    puts_at(18, 0, "Kernel returned!", A_RED);
}