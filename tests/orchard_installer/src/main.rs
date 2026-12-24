// SPDX-License-Identifier: GPL-2.0-or-later
//! Orchard's installer reads EliOS's release and plans an installation beside iOS on a 32 GB iPad.
//! Prints the plan. Nothing is written anywhere.
use orchard_boards::{install_plan as p, release};
use serde_json::json;
use sha2::{Digest, Sha256};

const APFS: &str = "7c3457ef-0000-11aa-aa11-00306543ecac";
const SECTOR: u64 = 4096;

fn read(r: &release::Receipt) -> Vec<u8> {
    let data = std::fs::read(&r.url).unwrap_or_else(|e| panic!("{}: {e}", r.url));
    assert_eq!(data.len() as u64, r.bytes, "{}: size", r.url);
    assert_eq!(format!("{:x}", Sha256::digest(&data)), r.sha256, "{}: checksum", r.url);
    data
}

/// 32 GB as Apple counts them; iOS keeps all but `free` bytes.
fn ipad(free: u64) -> p::Layout {
    let blocks = 32_000_000_000 / SECTOR;
    let ios = blocks - 6 - free / SECTOR;
    p::Layout::from_inspect(&json!({
        "disk": {"path": "/dev/nvme0n1", "sector": SECTOR, "bytes": blocks * SECTOR, "table_sha256": "0".repeat(64)},
        "partitions": [{"number": 1, "start": 6, "blocks": ios, "name": "Container", "type": APFS, "partuuid": "p1", "fs": "apfs"}],
        "free": if free > 0 { json!([{"start": 6 + ios, "blocks": free / SECTOR}]) } else { json!([]) },
    })).unwrap()
}

fn main() {
    let index = std::env::args().nth(1).expect("path of index.toml");
    let base = release::base_of(&index).to_owned();
    let text = std::fs::read_to_string(&index).unwrap();
    let manifest = release::parse_index(&text, &base).unwrap();
    let r = release::parse_release(std::str::from_utf8(&read(&manifest)).unwrap(), &base).unwrap();
    for part in [&r.root, &r.root_map, r.logo.as_ref().expect("a logo")] {
        read(part);
    }
    assert_eq!((r.name.as_str(), r.base.as_str(), r.account_user.as_deref(), r.account_pin), ("EliOS", "apk", Some("tablet"), false));
    assert_eq!(r.ready.as_deref(), Some("/run/orchard-ready"));
    assert!(!r.is_armv7(|_| false) && r.platforms.is_empty());

    let sizes = || p::Sizes { image_expanded: r.root.expanded_bytes.unwrap(), layer_expanded: 60 << 20, minimum_bytes: r.root_floor() };
    let entry = p::entry(&r.name, r.cmdline.as_deref(), "s5l8960x-j71.dtb");
    let make = |layout: &p::Layout| {
        let target = p::choose(layout, r.root_floor())?;
        let mut n = 0;
        let mut uuid = || { n += 1; format!("00000000-0000-4000-8000-{n:012}") };
        p::plan(layout, &target, sizes(), json!({}), json!({}), entry.clone(), None, r.account.clone(), &mut uuid)
    };
    // iOS fills the disk, or leaves too little: refused, never taken from iOS.
    for free in [0, 1_500_000_000] {
        assert!(make(&ipad(free)).is_err(), "{free} bytes should not be enough");
    }
    let layout = ipad(r.recommended_bytes.expect("a recommended size") + (512 << 20) + (2 << 20));
    let plan = make(&layout).unwrap();
    let ios_end = layout.partitions[0].start + layout.partitions[0].blocks;
    assert!(plan["remove"].is_null(), "the plan removes a partition: {plan}");
    for part in ["boot", "root"] {
        let start = plan[part]["start"].as_u64().unwrap();
        assert!(plan[part]["create"].as_bool() != Some(false) && start >= ios_end, "{part} lies in iOS's partition: {plan}");
    }
    assert!(plan["root"]["blocks"].as_u64().unwrap() * SECTOR >= r.recommended_bytes.unwrap());
    println!("{}", serde_json::to_string_pretty(&plan).unwrap());
    println!("ok   {} {}: Orchard's installer reads the release and plans it beside iOS", r.name, r.version);
}
