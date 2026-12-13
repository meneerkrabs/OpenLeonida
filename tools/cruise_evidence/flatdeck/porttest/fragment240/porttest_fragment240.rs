#[test]
fn porttest_fragment240() {
    use crate::container::rpf::{Rpf9Form,Rpf9Sections,write_rpf9_resource,read_rpf9_body};
    let (mut img,phys,_)=fragment();
    let map=img.alloc(0x20);
    img.ptr(8,map);img.put(map+8,&[1,1]);
    let body=Rpf9Sections{form:Rpf9Form::BlockMapped,virtual_section:img.bytes,physical:phys};
    let out=std::path::PathBuf::from(std::env::var("PORTTEST_OUT").unwrap());
    std::fs::write(out.join("frag240.rsc"),write_rpf9_resource(&body).unwrap()).unwrap();
    if let Ok(path)=std::env::var("PORTTEST_READBACK") {
        let saved=std::fs::read(path).unwrap();
        let (find,bytes)=read_rpf9_body(std::io::Cursor::new(&saved),0,u64::MAX).unwrap();
        let s=Rpf9Sections::of(&find,&bytes).unwrap();
        let model=read_drawable_with_bound(&s.virtual_section,Some(&s.physical)).unwrap();
        assert_eq!(model.fragment.archetype.unwrap().mass,5.0);
        assert_eq!(model.fragment.sets,2);
        println!("READBACK {} two sets, original mass",model.name);
    }
}
