#include "fxList.h"

#include <stddef.h>

ListItem_c::ListItem_c() {
  m_prev = nullptr;
  m_next = nullptr;
}

ListItem_c::~ListItem_c() {}

List_c::List_c() {
  m_head = nullptr;
  m_tail = nullptr;
  m_numItems = 0;
}

List_c::~List_c() {}

int32 List_c::AddItem(ListItem_c *item) {
  ListItem_c *headItem = m_head;

  m_head = item;
  item->m_prev = nullptr;
  item->m_next = headItem;

  if (headItem)
    headItem->m_prev = item;
  else
    m_tail = item;

  return m_numItems++;
}

int32 List_c::RemoveItem(ListItem_c *item) {
  ListItem_c *nextItem = item->m_next;
  ListItem_c *prevItem = item->m_prev;

  if (nextItem)
    nextItem->m_prev = prevItem;
  else
    m_tail = item->m_prev;

  if (prevItem)
    prevItem->m_next = nextItem;
  else
    m_head = item->m_next;

  return m_numItems--;
}

ListItem_c *List_c::RemoveHead() {
  ListItem_c *returnPtr = nullptr;

  if (m_head) {
    returnPtr = m_head;

    if (m_head == m_tail) {
      m_head = m_tail = nullptr;
    } else {
      m_head = m_head->m_next;

      if (m_head)
        m_head->m_prev = nullptr;
    }

    m_numItems--;

    return returnPtr;
  }

  return nullptr;
}

int32 List_c::RemoveAll() {
  m_head = nullptr;
  m_tail = nullptr;
  m_numItems = 0;

  return 0;
}

int32 List_c::GetNumItems() { return m_numItems; }

int32 List_c::AppendItem(ListItem_c *item) {
  ListItem_c *tailItem = m_tail;

  m_tail = item;
  item->m_prev = tailItem;
  item->m_next = nullptr;

  if (tailItem)
    tailItem->m_next = item;
  else
    m_head = item;

  return m_numItems++;
}

int32 List_c::InsertAfterItem(ListItem_c *item, ListItem_c *here) {
  ListItem_c *itemPtr = m_head;

  while (itemPtr != nullptr && here != itemPtr)
    itemPtr = itemPtr->m_next;

  if (itemPtr) {
    ListItem_c *nextItem = itemPtr->m_next;

    itemPtr->m_next = item;
    item->m_prev = itemPtr;
    item->m_next = nextItem;

    if (nextItem)
      nextItem->m_prev = item;
    else
      m_tail = item;
  }

  return m_numItems++;
}

int32 List_c::InsertBeforeItem(ListItem_c *item, ListItem_c *here) {
  ListItem_c *itemPtr = m_head;

  while (itemPtr != nullptr && here != itemPtr)
    itemPtr = itemPtr->m_next;

  if (itemPtr) {
    ListItem_c *prevItem = itemPtr->m_prev;

    itemPtr->m_prev = item;
    item->m_prev = prevItem;
    item->m_next = itemPtr;

    if (prevItem)
      prevItem->m_next = item;
    else
      m_head = item;
  }

  return m_numItems++;
}

ListItem_c *List_c::RemoveTail() {
  ListItem_c *returnPtr = m_tail;

  if (returnPtr) {
    // With one item left, m_tail becomes NULL and is written through
    // (RemoveHead checks, this doesn't).
    m_tail = returnPtr->m_prev;
    m_tail->m_next = nullptr;
    m_numItems--;

    return returnPtr;
  }

  return nullptr;
}

ListItem_c *List_c::GetTail() { return m_tail; }

ListItem_c *List_c::GetPrev(ListItem_c *item) { return item->m_prev; }

ListItem_c *List_c::GetItemOffset(bool8 head, int32 offset) {
  if (head) {
    ListItem_c *itemPtr = m_head;
    for (int32 i = 0; i < offset; i++) {
      if (itemPtr == nullptr)
        return nullptr;
      itemPtr = itemPtr->m_next;
    }
    return itemPtr;
  } else {
    ListItem_c *itemPtr = m_tail;
    for (int32 i = 0; i < offset; i++) {
      if (itemPtr == nullptr)
        return nullptr;
      itemPtr = itemPtr->m_prev;
    }
    return itemPtr;
  }
}
