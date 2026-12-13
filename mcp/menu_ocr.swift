import Foundation
import Vision
import AppKit
let d=FileHandle.standardInput.readDataToEndOfFile();guard let im=NSBitmapImageRep(data:d),let cg=im.cgImage,let ctx=CGContext(data:nil,width:cg.width,height:cg.height,bitsPerComponent:8,bytesPerRow:cg.width*4,space:CGColorSpaceCreateDeviceRGB(),bitmapInfo:CGImageAlphaInfo.noneSkipLast.rawValue) else {exit(2)}
let w=cg.width,h=cg.height;ctx.draw(cg,in:CGRect(x:0,y:0,width:w,height:h));let pixels=ctx.data!.assumingMemoryBound(to:UInt8.self)
func texts(_ rect:CGRect)->[String]{guard let c=cg.cropping(to:rect) else{return []};let req=VNRecognizeTextRequest();req.recognitionLevel = .accurate;req.minimumTextHeight=0.005;req.usesLanguageCorrection=false;try? VNImageRequestHandler(cgImage:c).perform([req]);return (req.results ?? []).compactMap{$0.topCandidates(1).first?.string}}
var selected:String?;var start=0
for y in Int(0.275*Double(h))..<Int(0.95*Double(h)){let hits=(0..<12).filter { i in let x=Int(Double(w)*(0.732+Double(i)*0.00022));let j=(y*w+x)*4;return Int(pixels[j+2])>100 && Int(pixels[j+2])-Int(pixels[j])>65 }.count;if hits>=9 {if start==0{start=y}}else if start>0{let ht=y-start;if ht>=Int(Double(h)*0.018) && ht<=Int(Double(h)*0.034){let s=texts(CGRect(x:Double(w)*0.751,y:Double(start-1),width:Double(w)*0.116,height:Double(ht+2)));if let t=s.first, !t.contains("AlexZero"){selected=t;break}};start=0}}
let all=texts(CGRect(x:Double(w)*0.725,y:Double(h)*0.17,width:Double(w)*0.22,height:Double(h)*0.77));let r:[String:Any]=["all":all,"selected":selected ?? ""];FileHandle.standardOutput.write(try JSONSerialization.data(withJSONObject:r))
