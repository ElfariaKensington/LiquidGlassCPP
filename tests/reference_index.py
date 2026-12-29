"""Small fixtures for both SDK paths. Uses no installed Apple frameworks."""
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1] / "tools"))
from ios_interfaces import declarations, labels
from swift_reference import availability, mappings, read


class ReferenceIndex(unittest.TestCase):
    def test_platforms(self):
        ios=mappings("ios")
        mac=mappings("macos")
        self.assertIn("UIGlassEffect",ios)
        self.assertNotIn("UIGlassEffect",mac)
        self.assertIn("ios::Glass",ios["Glass"])
        self.assertNotEqual(mac.get("Glass"),ios["Glass"])
        self.assertIn("ios::ButtonConfiguration",ios["UIButton.Configuration.prominentClearGlass()"])

    def test_availability(self):
        entries=[{"domain":"macOS","isUnconditionallyUnavailable":True},
                 {"domain":"iOS","introduced":{"major":27,"minor":1}}]
        self.assertEqual(availability({"availability":entries},"iOS"),"introduced 27.1")
        self.assertIsNone(availability({"availability":entries},"macOS"))
        self.assertIsNone(availability({"availability":[{"domain":"*","isUnconditionallyUnavailable":True}]},"iOS"))

    def test_public_interface(self):
        fixture="""@available(macOS 26.0, iOS 26.0, *)
public struct Glass {
  public static var regular: SwiftUICore::Glass {
    get
  }
  public func tint(_ color: Color?) -> Glass
  public static func == (a: Glass, b: Glass) -> Swift.Bool
  public func _helper() -> Glass
  internal func details()
  @available(iOS, unavailable)
  public var desktopOnly: Swift.Bool
}
@available(iOS 27.1, *)
extension SwiftUI.View {
  nonisolated public func glassEffect(_ glass: Glass = .regular, in shape: some Shape = Capsule()) -> some View
}
open class Button {
  open class func make(title: String) -> Self
}
@available(iOS, unavailable)
public struct Unavailable {
  public var hidden: Bool
}"""
        rows=list(declarations(fixture.splitlines(),"SwiftUICore",mappings("ios")))
        paths={r[0] for r in rows}
        self.assertEqual(paths,{"Glass","Glass.regular","Glass.tint(_:)","Glass.==(_:_:)",
                                 "View.glassEffect(_:in:)","Button","Button.make(title:)"})
        self.assertTrue(all(r[5] for r in rows if "Glass" in r[0] or "glassEffect" in r[0]))
        self.assertEqual(next(r[4] for r in rows if r[0].startswith("View.")),"introduced 27.1")
        self.assertEqual(labels('<A, B>(_ value: [A: B], title: String = "A, B", @ViewBuilder content: () -> (A, B))'),
                         "(_:title:content:)")

    def test_graph_owners(self):
        def symbol(owner,usr):
            return {"pathComponents":owner.split("."),"identifier":{"precise":usr},
                    "kind":{"displayName":"Property"},"declarationFragments":[{"spelling":"var flag: Bool"}]}
        graph={"module":{"name":"UIKit"},"symbols":[symbol("UIControl","parent"),symbol("UIButton","button"),
               symbol("UIButton.flag","shared"),symbol("UITab.flag","shared")],
               "relationships":[{"kind":"inheritsFrom","source":"button","target":"parent"}]}
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            (root/"UIKit.symbols.json").write_text(json.dumps(graph),encoding="utf-8")
            rows,bases=read(root,"ios",{},objc=True)
            self.assertEqual(bases,{"UIButton":"UIControl"})
            self.assertEqual(len(rows),4)
            self.assertTrue(all(r[1]=="UIKit (Objective-C)" for r in rows))

    def test_glass_entry_points(self):
        # A change in the SDK inventory must not silently break the public links.
        links=mappings("ios")
        for path in ("Glass.clear","Glass.regular","Glass.identity","Glass.tint(_:)","Glass.interactive(_:)",
                     "View.glassEffect(_:in:)","View.glassEffectID(_:in:)","View.glassEffectUnion(id:namespace:)",
                     "View.glassEffectTransition(_:)","GlassEffectContainer.init(spacing:content:)",
                     "GlassEffectTransition.identity","GlassEffectTransition.materialize",
                     "GlassEffectTransition.matchedGeometry","GlassButtonStyle.makeBody(configuration:)",
                     "GlassProminentButtonStyle.makeBody(configuration:)","UIGlassContainerEffect.spacing",
                     "UIGlassEffect.isInteractive","UIGlassEffect.tintColor","UIButton.Configuration.glass()",
                     "UIButton.Configuration.prominentGlass()","UIButton.Configuration.clearGlass()",
                     "UIButton.Configuration.prominentClearGlass()","TabRole.prominent",
                     "View.toolbarMinimizationBehavior(_:for:)","UINavigationItem.titleAlignment"):
            self.assertIn("ios::",links[path],path)


if __name__=="__main__":
    unittest.main()
