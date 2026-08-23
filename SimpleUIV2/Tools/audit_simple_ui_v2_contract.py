#!/usr/bin/env python3
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
files = [p for p in root.rglob("*") if p.suffix.lower() in {".h", ".cpp"} and "Tests" not in p.parts]
text = "\n".join(p.read_text(encoding="utf-8") for p in files)

for product in ("ECHO-TR", "FREQ-TR", "DISP-TR", "GRA-TR", "STRE-TR"):
    assert product.lower() not in text.lower(), f"Concrete product leaked into shared code: {product}"
assert not re.search(r"productId\s*==", text), "Shared code branches on productId"
for fragment in ("TR_SHARED_UI_V2_API_VERSION", "validateDefinition", "SimpleBindingStore",
                 "SimpleUiStateStore", "computeLayout", "makeContractFixtures", "VisualStyle::dark",
                 "SignatureModel", "delayTimeline", "signatureSemanticValue",
                 "ChoicePresentation", "segmented", "GroupLabelVisibility",
                 "fixedActions", "thumbToValueClearance"):
    assert fragment in text, f"Missing contract fragment: {fragment}"
signature_contract = root / "Contract/PRODUCT_VISUAL_SIGNATURES.md"
assert signature_contract.exists(), "Product visual signature contract is missing"
contract_text = signature_contract.read_text(encoding="utf-8")
for fragment in ("signature band", "eventSpacing", "recurrence", "satelliteDensity",
                 "feedbackPolarity", "Pinch Morph", "parallel fibres", "-36 dB", "28 generations"):
    assert fragment in contract_text, f"Missing visual-signature rule: {fragment}"
family_order_contract = root / "Contract/FINAL_SIMPLE_FAMILY_ORDER.md"
assert family_order_contract.exists(), "Final simple-family order contract is missing"
family_order = family_order_contract.read_text(encoding="utf-8")
for fragment in ("448 x 560", "`MAIN` and `I/O`", "72 px", "76 px",
                 "BIAS", "FOCUS", "HARM/SHADOW", "ALTERNATE", "FILTER OPTIONS",
                 "matching build/deploy hashes"):
    assert fragment in family_order, f"Missing final-family rule: {fragment}"
assert (root / "TRSimpleUIV2.cpp").stat().st_size >= 10000, "Compiled implementation is unexpectedly small"
assert all(p.stat().st_size <= 30000 for p in files if p.suffix.lower() == ".h"), "Implementation-heavy header found"
print(f"SimpleUIV2 contract audit passed ({len(files)} production files).")
