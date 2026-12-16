/*
 * ph_inton40.c - the "4.0 intonation" (DECtalk PC / hardware-style hat-pattern pitch rules)
 * used by the restored US English DECtalk 4.99 build (-DDT499; included from ph_inton.c).
 *
 * Reconstructed from the compiled phinton() of the restored engine and checked against it
 * (it renders the same samples).
 *
 * Differences from the 4.60 phinton (ph_inton1.c):
 *   - one hat pattern state carried across clauses (nrises_sofar, hat_loc_re_baseline are
 *     not reset per clause), at most 4 stress rises counted
 *   - stress pulse = (f0_stress_level[stress] + f0_phrase_position[rises]) * scale_str_rise/32,
 *     halved in questions; hat rise halved in questions
 *   - hat fall size depends on the next boundary / next stressed vowel (look-ahead)
 *   - continuation rise on commas (+7.1 Hz then +10.1 Hz) and questions (+18.1 then +25.1 Hz)
 *   - final fall on periods and exclamations scaled by assertiveness
 *   - a short release vowel (AX/IX, 4 frames) after a clause-final plosive or nasal (US English
 *     phonemes; only for ENGLISH_US - other languages leave it out, see INTON40_RELEASE_VOWEL)
 */
#include "dectalkf.h"
#include "ph_def.h"

extern short us_f0_stress_level[];
extern short us_f0_phrase_position[];
extern short us_featb[];

#ifndef INTON40_RELEASE_VOWEL
#ifdef ENGLISH_US
#define INTON40_RELEASE_VOWEL 1
#else
#define INTON40_RELEASE_VOWEL 0
#endif
#endif

/* feature bits used (allofeats / featb) */
#define I40_STRESS1     0x001   /* primary stress or emphasis */
#define I40_STRESSMASK  0x003
#define I40_BOUNDARY    0x1e0
#define I40_VPNEXT      0x0a0
#define I40_COMMA       0x0e0
#define I40_PERIOD      0x100
#define I40_QUEST       0x120
#define I40_HAT_BEGINS  0x200
#define I40_HAT_ENDS    0x400
#define I40_DUMMY_VOWEL 0x800
#define I40_FSYLL       0x001   /* featb */

/* stress of a phone in US terms: 0 none, 1 primary, 2 secondary, 3 emphasis.
   German marks stress with three bits (4 primary, 6 emphasis, 2 secondary, 3/1 weaker). */
#ifdef GERMAN
static int i40_stress(unsigned int f)
{
	switch (f & 7) { case 4: return 1; case 6: return 3; case 2: return 2; default: return 0; }
}
#else
#define i40_stress(f) ((int) ((f) & I40_STRESSMASK))
#endif
#define I40_FNASAL      0x080

/* stress-pulse and phrase-position tables of the ROM (p_us_rom_dt499.c) */
#define I40_STRESS_LEVEL us_f0_stress_level
#define I40_PHRASE_POSITION us_f0_phrase_position

static void f0cmd(PDPH_T pDph_t, short tar, short delay, short *cum)
{
	if (delay + *cum < 0)
		delay = -*cum;
	pDph_t->f0tim[pDph_t->nf0tot] = *cum + delay;
	pDph_t->f0tar[pDph_t->nf0tot] = tar;
	*cum = -delay;
	if (pDph_t->nf0tot < 249)
		pDph_t->nf0tot++;
}

void phinton (LPTTS_HANDLE_T phTTS)
{
	PDPH_T pDph_t = phTTS->pPHThreadData;
	PDPHSETTAR_ST pDphsettar = pDph_t->pSTphsettar;
	int i, n, q, state = 1, screw = 0, mf0 = 0;
	int ph, fb, prev_ph = 0, next_ph = 0;
	unsigned int feats, prev_feats = 0, bound;
	short cum = 0;

	pDph_t->nf0tot = 0;
	n = pDph_t->nallotot;
	if (n <= 0)
		return;

	/* question clause: any phone followed by a question mark */
	q = 0;
	for (i = 0; i < n; i++)
		if ((pDph_t->allofeats[i] & I40_BOUNDARY) == I40_QUEST) { q = 1; break; }

	for (i = 0; i < n; i++, n = pDph_t->nallotot)
	{
		unsigned short mode;

		if (i > 0)
		{
			prev_ph = pDph_t->allophons[i - 1] & 0xff;
			prev_feats = pDph_t->allofeats[i - 1];
		}
		if (i < n - 1)
			next_ph = pDph_t->allophons[i + 1] & 0xff;
		ph = pDph_t->allophons[i] & 0xff;
		fb = (unsigned short) us_featb[ph];
		mode = (unsigned short) pDph_t->f0mode;

		if (mode == 4 || mode == 5)
		{
			/* f0 given phone by phone */
			short v = pDph_t->user_f0[i];
			if (v != 0)
				f0cmd(pDph_t, (short) (v + 2000), 0, &cum);
			goto next_phone;
		}
		if (mode != 1 && mode != 3)
			goto next_phone;
		feats = pDph_t->allofeats[i];
		if (!(fb & I40_FSYLL))
			goto non_syllabic;

		/* ---- hat rise ---- */
		if ((feats & I40_HAT_BEGINS) && state == 1)
		{
			int hat, delay;
			if (mode == 1)
			{
				hat = ((pDph_t->size_hat_rise >> q) & 0x3ffc) | 2;
				delay = (feats & I40_HAT_ENDS) ? -13 : 0;
			}
			else
			{
				int bad;
				hat = (pDph_t->user_f0[mf0] - 200) * 10 + 2;
				bad = (hat <= 0 || hat >= 2000) || screw;
				screw = bad;
				delay = mstofr(pDph_t->user_offset[mf0]);
				mf0++;
				if (bad)
					hat = 2;
			}
			pDphsettar->hatsize = (short) hat;
			f0cmd(pDph_t, (short) hat, (short) delay, &cum);
			pDphsettar->hat_loc_re_baseline += pDphsettar->hatsize;
			state = 2;
		}

		/* ---- stress pulse ---- */
		if (i40_stress(feats) & I40_STRESS1)
		{
			int stress = i40_stress(feats);
			int targ, delay, c, v;

			targ = (I40_STRESS_LEVEL[stress] + I40_PHRASE_POSITION[pDphsettar->nrises_sofar]) >> q;
			delay = pDph_t->allodurs[i] >> 2;
			if (feats & (I40_HAT_ENDS | I40_PERIOD))
				delay = -9;
			if (stress == 3)
				delay = 0;
			if (pDph_t->f0mode == 3)
			{
				int bad;
				targ = (pDph_t->user_f0[mf0] - 1000) * 10 + 1;
				bad = (targ <= 0 || targ >= 2000) || screw;
				screw = bad;
				if (bad)
					targ = 1;
				delay = mstofr(pDph_t->user_offset[mf0]);
				mf0++;
			}
			c = pDph_t->scale_str_rise;
			if (stress == 3 && c < 16)
				c = 16;
			v = c * targ;
			f0cmd(pDph_t, (short) ((v / 32) | 1), (short) delay, &cum);
			if (pDphsettar->nrises_sofar <= 3)
				pDphsettar->nrises_sofar++;
		}

		bound = feats & I40_BOUNDARY;

		/* ---- hat fall ---- */
		if ((feats & I40_HAT_ENDS) && state == 2)
		{
			int fall, delay;
			if (pDph_t->f0mode == 1)
			{
				int d = pDph_t->allodurs[i], extra;
				delay = (d >= 30 ? d : 29) - 25;
				if (bound >= I40_VPNEXT)
					extra = bound == I40_COMMA ? 0x78 : bound == I40_VPNEXT ? 0 : 0xd4;
				else
				{
					/* look at the next vowel */
					int j;
					extra = 0xd4;
					for (j = i + 1; j < n; j++)
					{
						unsigned int f, b;
						if (!(us_featb[pDph_t->allophons[j] & 0xff] & I40_FSYLL))
							continue;
						f = pDph_t->allofeats[j];
						if (f & I40_HAT_BEGINS) { extra = 0; break; }
						if (!i40_stress(f))
							delay = d - 8;
						b = f & I40_BOUNDARY;
						if (b == I40_VPNEXT) { extra = 0; break; }
						if (b > I40_VPNEXT) { extra = 0x78; break; }
					}
				}
				extra <<= 4;
				if (bound == I40_QUEST)
					extra = 0x500;
				extra = ((extra * pDph_t->assertiveness) >> (16 + q)) & 0x3ffe;
				fall = (unsigned short) pDphsettar->hatsize + extra;
			}
			else
			{
				int bad;
				fall = (pDph_t->user_f0[mf0] - 400) * 10 + 2;
				bad = (fall <= 0 || fall >= 2000) || screw;
				screw = bad;
				if (bad)
					fall = 2;
				delay = mstofr(pDph_t->user_offset[mf0]);
				mf0++;
			}
			f0cmd(pDph_t, (short) -fall, (short) delay, &cum);
			pDphsettar->hat_loc_re_baseline -= (short) fall;
			state = 1;
		}

		/* ---- continuation rises ---- */
		if (bound == I40_QUEST)
		{
			f0cmd(pDph_t, 181, (short) (pDph_t->allodurs[i] - 13), &cum);
			f0cmd(pDph_t, 251, pDph_t->allodurs[i], &cum);
		}
		else if (bound == I40_COMMA)
		{
			f0cmd(pDph_t, 71, (short) (pDph_t->allodurs[i] - 10), &cum);
			f0cmd(pDph_t, 101, pDph_t->allodurs[i], &cum);
		}

		if (!((feats & I40_HAT_ENDS) && (i40_stress(feats) & I40_STRESS1)))
		{
			/* final fall on period / exclamation */
			if ((feats & 0x1a0) == I40_PERIOD)
				f0cmd(pDph_t, (short) (((pDph_t->assertiveness * -2096) >> 16) | 1),
				      (short) (pDph_t->allodurs[i] - 16), &cum);
			if (bound == I40_COMMA)
			{
				f0cmd(pDph_t, 71, (short) (pDph_t->allodurs[i] - 10), &cum);
				f0cmd(pDph_t, 101, pDph_t->allodurs[i], &cum);
			}
			else if (bound == I40_QUEST)
			{
				f0cmd(pDph_t, 181, (short) (pDph_t->allodurs[i] - 13), &cum);
				f0cmd(pDph_t, 251, pDph_t->allodurs[i], &cum);
			}
		}

non_syllabic:
		if (ph == 0)
		{
			/* silence: back to the baseline */
			if (pDphsettar->hat_loc_re_baseline != 0 && pDph_t->nf0tot > 0)
			{
				f0cmd(pDph_t, (short) -pDphsettar->hat_loc_re_baseline, 0, &cum);
				pDphsettar->hat_loc_re_baseline = 0;
			}
			if (i > 0)
				pDphsettar->nrises_sofar = 1;
			if (prev_feats & I40_PERIOD)
			{
				f0cmd(pDph_t, 0, 0, &cum);
				pDphsettar->hat_loc_re_baseline = 0;
				pDphsettar->nrises_sofar = 0;
			}
		}

next_phone:
		cum += pDph_t->allodurs[i];
		if (next_ph != 0)
			continue;
#if INTON40_RELEASE_VOWEL
		/* short release vowel after a clause-final plosive or nasal */
		if ((((unsigned short) (ph - 45) < 6) || (fb & I40_FNASAL)) && pDph_t->nallotot < 250)
		{
			int k;
			for (k = pDph_t->nallotot; k > i; k--)
			{
				pDph_t->allophons[k] = pDph_t->allophons[k - 1];
				pDph_t->allofeats[k] = pDph_t->allofeats[k - 1];
				pDph_t->allodurs[k] = pDph_t->allodurs[k - 1];
				pDph_t->user_f0[k] = pDph_t->user_f0[k - 1];
			}
			pDph_t->allophons[i + 1] = (PFUSA << PSFONT) | (17 + ((prev_ph < 5) || ((unsigned short) (ph - 47) < 2)));	/* US_AX or US_IX */
			pDph_t->allodurs[i + 1] = 4;
			pDph_t->allofeats[i + 1] = pDph_t->allofeats[i] | I40_DUMMY_VOWEL;
			i++;
			cum += 4;
			pDph_t->nallotot++;
		}
#endif
	}
}
