#!/usr/bin/env python3
"""Builds build/data/decks.json (catalogue v2) from research/decks_candidate.json.

The research file is the audited inventory (cut-off 2026-11-19): every full list was re-added by tests/ (40 cards, ids in the
local catalogue). This script only changes the shape: it adds the collection a deck is shown under, a Portuguese provenance
note, the evidence tier and the exact expected size, and it orders the entries so that the four decks of the previous file
keep indices 0..3 (saved preferences and online lobbies that used indices keep meaning the same hero).

Evidence tiers (the strictest reading of the brief):
  publisher    a publisher document shows this character's list (Deck Breakdown PDF, Doubles rulebook, 2014 rulebook)
  third-party  complete list, but only from the Card Dweeb "Official Deck Lists" account (not the publisher)
  conflict     publisher and database disagree in one slot; the database id is kept and flagged
  none         no list published (announced, partial or pre-release)
`verified` is true only for tier "publisher".
"""
import json
import pathlib
import sys

root = pathlib.Path(__file__).resolve().parent.parent
research = json.loads((root / "research" / "decks_candidate.json").read_text(encoding="utf-8"))
translations = json.loads((root / "build" / "data" / "pt_br.json").read_text(encoding="utf-8"))

ORDER = [
    # indices 0..3 are the previous file's decks, in the previous order
    "prismo", "the_lich", "princess_bubblegum", "lumpy_space_princess",
    "finn", "jake_duel", "bmo", "lady_rainicorn", "ice_king", "marceline", "lemongrab", "gunter", "fionna", "cake",
    "flame_princess", "fern", "peppermint_butler", "magic_man",
    "jake_doubles", "charlie", "grand_prix", "moniker",
    "adult_finn", "hunson_abadeer", "golb", "banana_guard", "prince_gumball", "marshall_lee",
    "jake_doubles_original_2016", "charlie_original_2016", "grand_prix_original_2016", "moniker_original_2016",
    "enchiridion_battle_box_deck_1", "enchiridion_battle_box_deck_2",
]

COLLECTIONS = [
    {"id": "cp-original", "title": "Collector's Packs originais", "subtitle": "Ultimate Collection: os mesmos 12 baralhos"},
    {"id": "line-2025", "title": "Linha 2025", "subtitle": "Flame Princess, Prismo e Peppermint Butler"},
    {"id": "doubles", "title": "Doubles Tournament", "subtitle": "2x2: baralhos com cartas Teamwork"},
    {"id": "campaign-2026", "title": "Campanha 2026", "subtitle": "Pré-lançamento: listas ainda não publicadas"},
    {"id": "other", "title": "Outros anúncios", "subtitle": "Doubles 2016 e Enchiridion Battle Box"},
]


def collection_of(deck):
    s = deck.get("set") or ""
    for code in ("cp1)", "cp2)", "cp3)", "cp4)", "cp5)", "cp6)"):
        if code in s:
            return "cp-original"
    for code in ("cp7)", "cp8)", "cp9)"):
        if code in s:
            return "line-2025"
    for code in ("cp10)", "cp11)", "cp12)"):
        if code in s:
            return "campaign-2026"
    if deck["id"] in ("jake_doubles", "charlie", "grand_prix", "moniker"):
        return "doubles"
    return "other"


CP7_RULEBOOK = "https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW-RULEBOOK-CP7-FLAMEPvFERN-compressed.pdf"
BOOKLET_REV2 = "https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW-CardBreakdown-3.5x7inch-REV2.pdf?v=1739481817"

# Found after the first pass (research/verification_evidence.md, 2026-11-19): publisher documents that show these lists.
EVIDENCE_OVERRIDE = {
    "flame_princess": {"page": "PDF page 7 (Deck Breakdown), CP7 rulebook", "url": CP7_RULEBOOK,
                       "note": "Lista de 40 cartas impressa no manual do Collector's Pack 7 da Cryptozoic (p. 7), idêntica à do Card Dweeb; o manual escreve 'Broil Coils' onde a carta impressa é 'Broils Coils'."},
    "fern": {"page": "PDF page 7 (Deck Breakdown), CP7 rulebook", "url": CP7_RULEBOOK,
             "note": "Lista de 40 cartas impressa no manual do Collector's Pack 7 da Cryptozoic (p. 7), idêntica à do Card Dweeb; o manual escreve 'Broil Coils' onde a carta impressa é 'Broils Coils'."},
    "marceline": {"page": "Deck Breakdown, REV2 (fev/2025)", "url": BOOKLET_REV2,
                  "note": "Lista de 40 cartas conferida com o livreto Deck Breakdown & Card Clarification (REV2, fev/2025) da Cryptozoic, que imprime Blood Transfusion; o PDF de 2023 imprimia 'Nightmare Fuel' por engano."},
    "cake": {"page": "Deck Breakdown, REV2 (fev/2025)", "url": BOOKLET_REV2,
             "note": "Lista de 40 cartas conferida com o livreto Deck Breakdown & Card Clarification (REV2, fev/2025) da Cryptozoic. Os PDFs da editora escrevem 'Sharp Guy' numa posição em que a carta impressa é Mr. Slicer (id 287): erro de nome do documento, não da carta."},
}
KNOWN_LANDSCAPES_OVERRIDE = {"hunson_abadeer": ["NiceLands", "IcyLands"]}   # Kickstarter update 4851886 (2026-11-06); tile split not published
DROPPED = {"enchiridion_battle_box_deck_1", "enchiridion_battle_box_deck_2"}   # the Battle Box is a storage box, not a deck product


def evidence_of(deck):
    if deck.get("status") != "full-list":
        return "none"
    if deck["id"] in EVIDENCE_OVERRIDE:
        return "publisher"
    if deck.get("conflicts"):
        return "conflict"
    return "publisher" if deck.get("publisher_confirmed") else "third-party"


EDITION_PT = {
    "cp-original": "Collector's Pack e Ultimate Collection (a fonte não distingue as impressões; identidade provada só para Finn e Jake)",
    "line-2025": "Linha 2025 (relançamento do Kickstarter de 2025)",
    "doubles": "Doubles Tournament Deluxe (manual de 2025 e PDF Deck Breakdown de 2023)",
    "campaign-2026": "Campanha Kickstarter 2026 (pré-lançamento)",
    "other": "Anúncio ou ficha parcial",
}

CONFLICT_PT = {
    "marceline": "A editora imprime Nightmare Fuel numa posição em que o Card Dweeb tem Blood Transfusion (id 195). Mantido o id do Card Dweeb; falta conferir a carta física ou o livreto de esclarecimentos.",
    "cake": "A editora imprime Sharp Guy numa posição em que o Card Dweeb tem Mr. Slicer (id 287). Mantido o id do Card Dweeb; falta conferir a carta física ou o livreto de esclarecimentos.",
}


def pt_name(deck):
    hero = deck.get("hero")
    entry = translations.get(str(hero)) if hero else None
    return (entry or {}).get("n") or deck.get("name") or deck["id"]


def note_of(deck, tier):
    did = deck["id"]
    if did in EVIDENCE_OVERRIDE:
        return EVIDENCE_OVERRIDE[did]["note"]
    if tier == "publisher":
        if did in ("finn", "jake_duel"):
            return ("Lista de 40 cartas conferida com o PDF Deck Breakdown da Cryptozoic (2023) e com a lista impressa no manual de 2014: "
                    "as duas fontes batem carta por carta.")
        if deck.get("format") == "doubles":
            return ("Lista de 40 cartas (3 Teamwork) conferida com o manual do Doubles Deluxe (2025) e com o PDF Deck Breakdown (2023): "
                    "idênticos.")
        return "Lista de 40 cartas conferida com o PDF Deck Breakdown da Cryptozoic (2023); idêntica à do Card Dweeb."
    if tier == "conflict":
        what = {"marceline": "o PDF imprime Nightmare Fuel onde o Card Dweeb tem Blood Transfusion",
                "cake": "o PDF imprime Sharp Guy onde o Card Dweeb tem Mr. Slicer"}.get(did, "uma carta difere")
        return f"Lista de 40 cartas do Card Dweeb; a editora discorda em 1 carta ({what}). Mantido o id do Card Dweeb; conflito em aberto."
    if tier == "third-party":
        return ("Lista de 40 cartas da conta 'Official Deck Lists' do Card Dweeb (terceiro). Não encontrei lista da editora "
                "para este deck; a soma e os ids foram conferidos.")
    status = deck.get("status")
    if status == "partial":
        return "Lista completa ainda não publicada (pré-lançamento ou ficha parcial)."
    return "Anunciado: o conteúdo do baralho ainda não foi identificado."


decks_in = {d["id"]: d for d in research["decks"]}
ORDER = [d for d in ORDER if d not in DROPPED]
missing = [d for d in ORDER if d not in decks_in]
extra = [d for d in decks_in if d not in ORDER and d not in DROPPED]
if missing or extra:
    sys.exit(f"order mismatch: missing {missing} extra {extra}")

out_decks = []
for did in ORDER:
    d = decks_in[did]
    tier = evidence_of(d)
    entry = {
        "id": did,
        "name": pt_name(d),
        "name_en": d.get("name_en") or d.get("name"),
        "character": d.get("character") or d.get("name"),
        "product": d.get("product") or "",
        "set": d.get("set") or "",
        "collection": collection_of(d),
        "edition": EDITION_PT[collection_of(d)],
        "format": d.get("format", "duel"),
        "status": d.get("status"),
        "evidence": tier,
        "verified": tier == "publisher",
        "hero": d.get("hero") or None,
        "landscapes": d.get("landscapes") or [],
        "landscape_types_known": KNOWN_LANDSCAPES_OVERRIDE.get(did, d.get("landscape_types_known", [])),
        "expected_total": 40 if d.get("status") == "full-list" else 0,
        "teamwork": d.get("teamwork", []),
        "cards": d.get("cards", []),
        "conflict": "" if did in EVIDENCE_OVERRIDE else (CONFLICT_PT.get(did, "") if d.get("conflicts") else ""),
        "sources": ([{"url": EVIDENCE_OVERRIDE[did]["url"], "page": EVIDENCE_OVERRIDE[did]["page"]}] if did in EVIDENCE_OVERRIDE else []) +
                   [{"url": s.get("url", ""), "page": s.get("page", "")} for s in d.get("sources", [])],
        "note": note_of(d, tier),
    }
    if entry["hero"] is None:
        del entry["hero"]
    out_decks.append(entry)

doc = {
    "about": ("Catálogo de baralhos oficiais de jogador do Adventure Time: Card Wars físico, até %s. 'cards' = [id da carta no Card Dweeb, cópias]. "
              "Gerado por tools/make_decks_json.py a partir de research/decks_candidate.json (relatório em research/deck_inventory.md). "
              "'evidence': publisher = a editora publica a lista; third-party = lista completa só do Card Dweeb; conflict = a editora discorda em 1 carta; "
              "none = sem lista publicada. 'verified' só é true com evidence publisher." % research["cutoff_date"]),
    "cutoff": research["cutoff_date"],
    "collections": COLLECTIONS,
    "decks": out_decks,
}
target = root / "build" / "data" / "decks.json"
target.write_text(json.dumps(doc, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
full = [d for d in out_decks if d["status"] == "full-list"]
print(f"wrote {target} with {len(out_decks)} entries ({len(full)} full lists, {sum(d['verified'] for d in out_decks)} publisher-confirmed)")
