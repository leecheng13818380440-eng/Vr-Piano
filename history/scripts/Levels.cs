using System;
using System.Linq;
class Levels {
 static void Main(string[] a){
 var p=Practice.Load(a[0]);
 foreach(var g in p.notes.GroupBy(h=>h.part)){
 var n=g.ToArray();
 Console.WriteLine("part={0} notes={1} keys={2} range={3}-{4} together={5} jump={6} duration={7}",g.Key,n.Length,string.Join(",",n.Select(h=>h.key).Distinct()),n.Min(h=>h.key),n.Max(h=>h.key),n.GroupBy(h=>h.start).Max(v=>v.Count()),n.Zip(n.Skip(1),(x,y)=>Math.Abs(x.key-y.key)).DefaultIfEmpty().Max(),n.Last().end);
 }}
}
