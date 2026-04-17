//> Hash Tables table-c
#include <stdlib.h>
#include <string.h>

#include "memory.h"
#include "object.h"
#include "table.h"
#include "value.h"

//> max-load
#define TABLE_MAX_LOAD 0.75

//< max-load
void initTable(Table* table) {
  table->count = 0;
  table->capacity = 0;
  table->entries = NULL;
}
//> free-table
void freeTable(Table* table) {
  FREE_ARRAY(Entry, table->entries, table->capacity);
  initTable(table);
}
//< free-table
//> find-entry
//> omit
// NOTE: The "Optimization" chapter has a manual copy of this function.
// If you change it here, make sure to update that copy.
//< omit
static bool keysEqual(Value a, Value b) {
  return valuesEqual(a, b);
}

static uint32_t hashBits(uint64_t bits) {
  uint32_t hash = 2166136261u;
  for (int i = 0; i < 8; i++) {
    hash ^= (uint8_t)(bits & 0xff);
    hash *= 16777619;
    bits >>= 8;
  }
  return hash;
}

static uint32_t hashValue(Value key) {
  if (IS_NIL(key)) return 1;
  if (IS_BOOL(key)) return AS_BOOL(key) ? 2 : 3;
  if (IS_NUMBER(key)) {
    union {
      double num;
      uint64_t bits;
    } data;
    data.num = AS_NUMBER(key);
    return hashBits(data.bits);
  }

  if (IS_OBJ(key)) {
    if (OBJ_TYPE(key) == OBJ_STRING) {
      return AS_STRING(key)->hash;
    }

    // Use identity hashing for non-string objects.
    return hashBits((uint64_t)(uintptr_t)AS_OBJ(key));
  }

  return 0;
}

static Entry* findEntry(Entry* entries, int capacity, Value key) {
/* Hash Tables find-entry < Optimization initial-index
  uint32_t index = key->hash % capacity;
*/
//> Optimization initial-index
  uint32_t index = hashValue(key) & (capacity - 1);
//< Optimization initial-index
//> find-entry-tombstone
  Entry* tombstone = NULL;

//< find-entry-tombstone
  for (;;) {
    Entry* entry = &entries[index];
/* Hash Tables find-entry < Hash Tables find-tombstone
    if (entry->key == key || entry->key == NULL) {
      return entry;
    }
*/
//> find-tombstone
    if (entry->state == ENTRY_EMPTY) {
      // Empty entry.
      return tombstone != NULL ? tombstone : entry;
    } else if (entry->state == ENTRY_TOMBSTONE) {
      // We found a tombstone.
      if (tombstone == NULL) tombstone = entry;
    } else if (entry->state == ENTRY_OCCUPIED &&
               keysEqual(entry->key, key)) {
      // We found the key.
      return entry;
    }
//< find-tombstone

/* Hash Tables find-entry < Optimization next-index
    index = (index + 1) % capacity;
*/
//> Optimization next-index
    index = (index + 1) & (capacity - 1);
//< Optimization next-index
  }
}
//< find-entry
//> table-get
bool tableGet(Table* table, Value key, Value* value) {
  if (table->count == 0) return false;

  Entry* entry = findEntry(table->entries, table->capacity, key);
  if (entry->state != ENTRY_OCCUPIED) return false;

  *value = entry->value;
  return true;
}
//< table-get
//> table-adjust-capacity
static void adjustCapacity(Table* table, int capacity) {
  Entry* entries = ALLOCATE(Entry, capacity);
  for (int i = 0; i < capacity; i++) {
    entries[i].state = ENTRY_EMPTY;
    entries[i].key = NIL_VAL;
    entries[i].value = NIL_VAL;
  }
//> re-hash

//> resize-init-count
  table->count = 0;
//< resize-init-count
  for (int i = 0; i < table->capacity; i++) {
    Entry* entry = &table->entries[i];
    if (entry->state != ENTRY_OCCUPIED) continue;

    Entry* dest = findEntry(entries, capacity, entry->key);
    dest->state = ENTRY_OCCUPIED;
    dest->key = entry->key;
    dest->value = entry->value;
//> resize-increment-count
    table->count++;
//< resize-increment-count
  }
//< re-hash

//> Hash Tables free-old-array
  FREE_ARRAY(Entry, table->entries, table->capacity);
//< Hash Tables free-old-array
  table->entries = entries;
  table->capacity = capacity;
}
//< table-adjust-capacity
//> table-set
bool tableSet(Table* table, Value key, Value value) {
//> table-set-grow
  if (table->count + 1 > table->capacity * TABLE_MAX_LOAD) {
    int capacity = GROW_CAPACITY(table->capacity);
    adjustCapacity(table, capacity);
  }

//< table-set-grow
  Entry* entry = findEntry(table->entries, table->capacity, key);
  bool isNewKey = entry->state != ENTRY_OCCUPIED;
/* Hash Tables table-set < Hash Tables set-increment-count
  if (isNewKey) table->count++;
*/
//> set-increment-count
  if (isNewKey && entry->state == ENTRY_EMPTY) table->count++;
//< set-increment-count

  entry->state = ENTRY_OCCUPIED;
  entry->key = key;
  entry->value = value;
  return isNewKey;
}
//< table-set
//> table-delete
bool tableDelete(Table* table, Value key) {
  if (table->count == 0) return false;

  // Find the entry.
  Entry* entry = findEntry(table->entries, table->capacity, key);
  if (entry->state != ENTRY_OCCUPIED) return false;

  // Place a tombstone in the entry.
  entry->state = ENTRY_TOMBSTONE;
  entry->key = NIL_VAL;
  entry->value = NIL_VAL;
  return true;
}
//< table-delete
//> table-add-all
void tableAddAll(Table* from, Table* to) {
  for (int i = 0; i < from->capacity; i++) {
    Entry* entry = &from->entries[i];
    if (entry->state == ENTRY_OCCUPIED) {
      tableSet(to, entry->key, entry->value);
    }
  }
}
//< table-add-all
//> table-find-string
ObjString* tableFindString(Table* table, const char* chars,
                           int length, uint32_t hash) {
  if (table->count == 0) return NULL;

/* Hash Tables table-find-string < Optimization find-string-index
  uint32_t index = hash % table->capacity;
*/
//> Optimization find-string-index
  uint32_t index = hash & (table->capacity - 1);
//< Optimization find-string-index
  for (;;) {
    Entry* entry = &table->entries[index];
    if (entry->state == ENTRY_EMPTY) {
      return NULL;
    } else if (entry->state == ENTRY_OCCUPIED &&
               IS_STRING(entry->key) &&
               AS_STRING(entry->key)->length == length &&
               AS_STRING(entry->key)->hash == hash &&
               memcmp(AS_STRING(entry->key)->chars, chars, length) == 0) {
      // We found it.
      return AS_STRING(entry->key);
    }

/* Hash Tables table-find-string < Optimization find-string-next
    index = (index + 1) % table->capacity;
*/
//> Optimization find-string-next
    index = (index + 1) & (table->capacity - 1);
//< Optimization find-string-next
  }
}
//< table-find-string
//> Garbage Collection table-remove-white
void tableRemoveWhite(Table* table) {
  for (int i = 0; i < table->capacity; i++) {
    Entry* entry = &table->entries[i];
    if (entry->state == ENTRY_OCCUPIED &&
        IS_OBJ(entry->key) &&
        !AS_OBJ(entry->key)->isMarked) {
      tableDelete(table, entry->key);
    }
  }
}
//< Garbage Collection table-remove-white
//> Garbage Collection mark-table
void markTable(Table* table) {
  for (int i = 0; i < table->capacity; i++) {
    Entry* entry = &table->entries[i];
    markValue(entry->key);
    markValue(entry->value);
  }
}
//< Garbage Collection mark-table
