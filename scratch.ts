type Primitive = null|string|boolean|number;

const Null = 'null' as const;
const Num = 'num' as const;
const Str = 'str' as const;
const Id = 'id' as const;
const Bool = 'bool' as const;
const NullableNum = 'nullable_num' as const;
const NullableStr = 'nullable_str' as const;
const NullableBool = 'nullable_bool' as const;

type KeyType2 = typeof Num|typeof Str|typeof Null|typeof Id|typeof Bool;

type KeySetEntry<K extends string, V extends KeyType2> = {
  [key in K]: Key<K, V>
};

type Key<K extends string, V extends KeyType2> = {
  key: K,
  value: V
};

/*type KeySet =
  KeySetEntry<'cow', typeof Num> &
  KeySetEntry<'cat', typeof Str>;

const k: KeySet = {
    "cow": { 'key': "cow", "value": "num"},
    "cat": { 'key': "cat", "value": "str"}
};*/


type KeySet = {};

const empty = () => {
  const ks: KeySet = {};
  return {
    addKey: addKey(ks),
  };
};

// type AddKey<>

type ErrorBrand<T extends string> = {
  [k in T]: void
};


type AssertCompatible<KS extends KeySet, K extends string, V extends KeyType2> =
    K extends keyof KS ?
    ([KS[K]] extends [Key<K, V>] ?
         K :
         ErrorBrand<`Can't add <${K}, ${V}> to KeySet since ${
             K} is already set to`>) :
    K;

type AddKey<KS extends {}> = {
  addKey: <K extends string, V extends KeyType2>(
      maybeKey: AssertCompatible<KS, K, V>, value: V) =>
      AddKey<KS&KeySetEntry<K, V>>,
  ks: KS
};

const addKey = <KS extends {}>(ks: KS) => {
  return <K extends string, V extends KeyType2>(
             maybeKey: AssertCompatible<KS, K, V>,
             value: V): AddKey<KS&KeySetEntry<K, V>> => {
    const key = maybeKey as K;
    const entry = {[key]: {key, value}} as KeySetEntry<K, V>;
    const nextKs: KS&KeySetEntry<K, V> = Object.assign({}, ks, entry);
    return {
      addKey: addKey(nextKs),
      ks: nextKs,
    };
  };
};

const mine = empty().addKey('foo', Num).addKey('foo', Num).addKey('bar', Str);
console.log(mine);
