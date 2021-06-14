import { createEmptyRecordConfig } from "../common/state";
import { createEmptyRecordConfig2 } from "./validate_better";

test("new empty config matches the old one", () => {
  expect(createEmptyRecordConfig2()).toEqual(createEmptyRecordConfig());
});
