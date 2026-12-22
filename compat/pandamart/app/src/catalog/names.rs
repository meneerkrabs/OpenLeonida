// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../../LICENSE-PandaMart-MIT.txt.
//! Host-supplied shopnames text. Only snapshot construction allocates.
use super::Item;
use std::collections::BTreeMap;

// v7 shop::HOUSES numbers, before the garage/home split.
const HOUSES: [u32; 30] = [
    0x01c6_75fb,
    0x03a8_c82a,
    0x16aa_abe0,
    0x1d28_5cdb,
    0x1d29_20c4,
    0x242f_09fb,
    0x2579_7657,
    0x2bfc_1c7d,
    0x398a_64a7,
    0x3a65_e599,
    0x3bb3_ec12,
    0x3bbf_01dd,
    0x3ce7_6600,
    0x4035_403b,
    0x4b6d_c92f,
    0x54b8_0379,
    0x5c9c_70e7,
    0x5f52_94a6,
    0x6a1e_2fa5,
    0x6b73_f22b,
    0x7223_969a,
    0x7225_4fb4,
    0x8239_8b06,
    0x846a_e545,
    0x85e7_36e9,
    0xa5e2_22d4,
    0xba1c_a319,
    0xbb1c_2bf6,
    0xcb30_8c9e,
    0xd113_02f8,
];

pub(super) fn resolve(items: &[Item], supplied: &[(u32, &str)]) -> BTreeMap<u32, String> {
    let mut names = BTreeMap::new();
    if supplied.is_empty() {
        return names;
    }
    for i in items {
        if matches!(i.key, 0x20be_ddd0 | 0xd7be_a08e)
            || (i.valet.is_none() && !HOUSES.contains(&i.key))
        {
            continue;
        }
        if let Some((_, raw)) = supplied.iter().find(|(k, _)| *k == i.key) {
            let name = plain(raw.as_bytes());
            if !name.is_empty() {
                names.insert(i.key, name);
            }
        }
    }
    let mut shown = BTreeMap::new();
    for i in items {
        let Some(name) = names.get(&i.key) else {
            continue;
        };
        let shared = names.values().filter(|n| *n == name).take(2).count() > 1;
        let suffix = if shared {
            match HOUSES.iter().position(|k| *k == i.key) {
                Some(n) => format!(" ({:02})", n + 1),
                None => format!(" ({})", i.name),
            }
        } else {
            String::new()
        };
        let max = 31usize.saturating_sub(suffix.len()).max(8);
        let prefix = &name[..name.len().min(max)]; // plain is ASCII
        shown.insert(i.key, format!("{}{suffix}", prefix.trim_end()));
    }
    shown
}

fn plain(raw: &[u8]) -> String {
    let text = String::from_utf8_lossy(raw);
    let chars: Vec<char> = text.chars().collect();
    let mut out = String::new();
    let mut i = 0;
    while i < chars.len() {
        let c = chars[i];
        i += 1;
        let close = match c {
            '~' => Some('~'),
            '<' => Some('>'),
            _ => None,
        };
        if let Some(n) =
            close.and_then(|close| chars[i..].iter().take(32).position(|x| *x == close))
        {
            i += n + 1;
            continue;
        }
        let mapped: &str = match c {
            ' '..='~' => {
                out.push(c);
                continue;
            }
            c if c.is_whitespace() => " ",
            '\u{2018}' | '\u{2019}' | '\u{00b4}' => "'",
            '\u{201c}' | '\u{201d}' => "\"",
            '\u{2013}' | '\u{2014}' | '\u{2212}' => "-",
            '\u{2026}' => "...",
            '\u{c0}'..='\u{c5}' => "A",
            '\u{e0}'..='\u{e5}' => "a",
            '\u{c6}' => "AE",
            '\u{e6}' => "ae",
            '\u{c7}' => "C",
            '\u{e7}' => "c",
            '\u{c8}'..='\u{cb}' => "E",
            '\u{e8}'..='\u{eb}' => "e",
            '\u{cc}'..='\u{cf}' => "I",
            '\u{ec}'..='\u{ef}' => "i",
            '\u{d1}' => "N",
            '\u{f1}' => "n",
            '\u{d2}'..='\u{d6}' | '\u{d8}' => "O",
            '\u{f2}'..='\u{f6}' | '\u{f8}' => "o",
            '\u{d9}'..='\u{dc}' => "U",
            '\u{f9}'..='\u{fc}' => "u",
            '\u{dd}' => "Y",
            '\u{fd}' | '\u{ff}' => "y",
            '\u{df}' => "ss",
            _ => "",
        };
        out.push_str(mapped);
    }
    out.split_whitespace().collect::<Vec<_>>().join(" ")
}
