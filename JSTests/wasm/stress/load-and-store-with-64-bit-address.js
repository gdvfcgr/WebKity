import { instantiate } from "../wabt-wrapper.js";
import * as assert from "../assert.js";

const storeTypes = [
  {type: "i32", suffix: ""},
  {type: "i64", suffix: ""},
  {type: "f32", suffix: ""},
  {type: "f64", suffix: ""},
  {type: "i32", suffix: "8"},
  {type: "i32", suffix: "16"},
  {type: "i64", suffix: "8"},
  {type: "i64", suffix: "16"},
  {type: "i64", suffix: "32"},
];

const loadTypes = [
  {type: "i32", suffix: ""},
  {type: "i64", suffix: ""},
  {type: "f32", suffix: ""},
  {type: "f64", suffix: ""},
  {type: "i32", suffix: "8_s"},
  {type: "i32", suffix: "8_u"},
  {type: "i32", suffix: "16_s"},
  {type: "i32", suffix: "16_u"},
  {type: "i64", suffix: "8_s"},
  {type: "i64", suffix: "8_u"},
  {type: "i64", suffix: "16_s"},
  {type: "i64", suffix: "16_u"},
  {type: "i64", suffix: "32_s"},
  {type: "i64", suffix: "32_u"},
];

function getWasmTypeWidth(wasmType) {
  return wasmType.endsWith("64") ? 8 : 4;
}


let wat = `
(module
    (memory i64 1)
    ${
      storeTypes.map(storeType =>
        `(func (export "${storeType.type}_store${storeType.suffix}") (param $sz i64) (param $data ${storeType.type})
            (${storeType.type}.store${storeType.suffix} (local.get $sz) (local.get $data))
        )`).join('')
    }
    ${
      loadTypes.map(loadType =>
        `(func (export "${loadType.type}_load${loadType.suffix}") (param $sz i64) (result ${loadType.type})
            (${loadType.type}.load${loadType.suffix} (local.get $sz))
        )`).join('')
    }
)`;

async function test() {
  const instance = await instantiate(wat, {}, {reference_types: true});
  const exports = instance.exports;

  let index = 0;
  const valueToLoad = 42;
  storeTypes.forEach((storeType) => {
    // store value 42 at index
    exports[`${storeType.type}_store${storeType.suffix}`](index, valueToLoad);
    // increment index by the width that was stored
    index += getWasmTypeWidth(storeType.type);
  });
  
  index = 0;
  loadTypes.forEach((loadType) => {
    // load value from index
    const result = exports[`${loadType.type}_load${loadType.suffix}`](index);

    assert.eq(Number(result), Number(valueToLoad));

    // read the same adress for signed and unsigned values
    if (!loadType.suffix.endsWith("_s")) 
      // increment index by the width that was stored
      index += getWasmTypeWidth(loadType.type);
  });
}

await assert.asyncTest(test());
