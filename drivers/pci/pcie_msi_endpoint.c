/****************************************************************************
 * drivers/pci/pcie_msi_endpoint.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Register layout follows PCI Local Bus Specification revision 3.0,
 * sections 6.8.1 and 6.8.2. This implementation uses DWORD accesses so the
 * capability header, read-only fields and reserved data word are preserved.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "pcie_msi_endpoint.h"

#define PCI_COMMAND_STATUS        0x004u
#define PCI_COMMAND_MEMORY        (1u << 1)
#define PCI_COMMAND_BUS_MASTER    (1u << 2)
#define PCI_MSI_CAP_ID            0x05u
#define PCI_MSI_CONTROL_RESERVED  0xfe000000u
#define PCI_MSI_64BIT_CONTROL     0x0080u
#define PCI_MSI_PER_VECTOR_MASK   0x0100u
#define PCI_MSI_ENABLE_WORD       (1u << 16)
#define PCI_MSI_MME_WORD_MASK     0x000e0000u
#define PCI_MSI_MAX_OFFSET        0xf4u

static bool valid(const struct pcie_msi_endpoint_s *endpoint)
{
  return endpoint != NULL && endpoint->identity == endpoint &&
         endpoint->ready && endpoint->io.read32 != NULL &&
         endpoint->io.write32 != NULL && endpoint->io.write16 != NULL &&
         endpoint->io.barrier != NULL;
}

static int read_word(struct pcie_msi_endpoint_s *endpoint,
                     unsigned int offset, uint32_t *value)
{
  int ret;

  if (value == NULL || (offset & 3u) != 0 || offset > 0xfcu)
    {
      return -EINVAL;
    }

  ret = endpoint->io.read32(endpoint->io.context, offset, value);
  return ret > 0 ? -EIO : ret;
}

static int write_word(struct pcie_msi_endpoint_s *endpoint,
                      unsigned int offset, uint32_t value)
{
  int ret;

  if ((offset & 3u) != 0 || offset > 0xfcu)
    {
      return -EINVAL;
    }

  ret = endpoint->io.write32(endpoint->io.context, offset, value);
  if (ret == 0)
    {
      endpoint->io.barrier(endpoint->io.context);
    }
  return ret > 0 ? -EIO : ret;
}

static int write_halfword(struct pcie_msi_endpoint_s *endpoint,
                          unsigned int offset, uint16_t value)
{
  int ret;

  if ((offset & 1u) != 0 || offset > 0xfeu)
    {
      return -EINVAL;
    }

  ret = endpoint->io.write16(endpoint->io.context, offset, value);
  if (ret == 0)
    {
      endpoint->io.barrier(endpoint->io.context);
    }
  return ret > 0 ? -EIO : ret;
}

static int snapshot(struct pcie_msi_endpoint_s *endpoint, uint32_t words[3])
{
  int ret;

  ret = read_word(endpoint, endpoint->offset, &words[0]);
  if (ret == 0)
    {
      ret = read_word(endpoint, endpoint->offset + 4u, &words[1]);
    }
  if (ret == 0)
    {
      ret = read_word(endpoint, endpoint->offset + 8u, &words[2]);
    }
  return ret;
}

static int command_ready(struct pcie_msi_endpoint_s *endpoint)
{
  uint32_t value;
  int ret = read_word(endpoint, PCI_COMMAND_STATUS, &value);

  if (ret != 0)
    {
      return ret;
    }
  return (value & (PCI_COMMAND_MEMORY | PCI_COMMAND_BUS_MASTER)) ==
         (PCI_COMMAND_MEMORY | PCI_COMMAND_BUS_MASTER) ?
         0 : -ENOTSUP;
}

static uint32_t original_without_enable(uint32_t word)
{
  return word & ~PCI_MSI_ENABLE_WORD;
}

static uint32_t configured_control(const uint32_t original[3],
                                   bool enabled)
{
  uint32_t word = original[0] & ~(PCI_MSI_ENABLE_WORD |
                                   PCI_MSI_MME_WORD_MASK);
  return enabled ? word | PCI_MSI_ENABLE_WORD : word;
}

static int restore_disabled(struct pcie_msi_endpoint_s *endpoint)
{
  uint32_t first = original_without_enable(endpoint->original[0]);
  uint32_t observed;
  int ret;

  /* Disable first, before touching address or data. A failed write may
   * have taken effect, so only a verified Enable=0 permits restoration of
   * the remaining words.
   */
  ret = write_word(endpoint, endpoint->offset, first);
  if (ret == 0)
    {
      ret = read_word(endpoint, endpoint->offset, &observed);
      if (ret == 0 && (observed & PCI_MSI_ENABLE_WORD) != 0)
        {
          ret = -EIO;
        }
    }
  if (ret == 0)
    {
      ret = write_word(endpoint, endpoint->offset + 4u,
                       endpoint->original[1]);
    }
  if (ret == 0)
    {
      ret = write_word(endpoint, endpoint->offset + 8u,
                       endpoint->original[2]);
    }
  if (ret == 0)
    {
      ret = read_word(endpoint, endpoint->offset, &observed);
      if (ret == 0 && observed != first)
        {
          ret = -EIO;
        }
    }
  if (ret == 0)
    {
      ret = read_word(endpoint, endpoint->offset + 4u, &observed);
      if (ret == 0 && observed != endpoint->original[1])
        {
          ret = -EIO;
        }
    }
  if (ret == 0)
    {
      ret = read_word(endpoint, endpoint->offset + 8u, &observed);
      if (ret == 0 && observed != endpoint->original[2])
        {
          ret = -EIO;
        }
    }
  return ret;
}

int pcie_msi_endpoint_initialize(struct pcie_msi_endpoint_s *endpoint,
                                 unsigned int offset,
                                 const struct pcie_msi_endpoint_io_s *io)
{
  struct pcie_msi_endpoint_s candidate;
  uint32_t control;
  int ret;

  if (endpoint == NULL || io == NULL || io->read32 == NULL ||
      io->write32 == NULL || io->write16 == NULL || io->barrier == NULL ||
      endpoint->identity != NULL || endpoint->ready ||
      offset < 0x40u || offset > PCI_MSI_MAX_OFFSET ||
      (offset & 3u) != 0)
    {
      return -EINVAL;
    }

  memset(&candidate, 0, sizeof(candidate));
  candidate.io = *io;
  candidate.offset = offset;
  candidate.identity = &candidate;
  ret = snapshot(&candidate, candidate.original);
  if (ret != 0)
    {
      return ret;
    }
  if ((candidate.original[0] & 0xffu) != PCI_MSI_CAP_ID)
    {
      return -EINVAL;
    }
  unsigned int next = (candidate.original[0] >> 8) & 0xffu;
  if (next != 0 &&
      (next < 0x40u || next > 0xfcu || (next & 3u) != 0))
    {
      return -EILSEQ;
    }
  control = candidate.original[0] >> 16;
  if ((control & (PCI_MSI_64BIT_CONTROL |
                  PCI_MSI_PER_VECTOR_MASK)) != 0)
    {
      return -ENOTSUP;
    }
  if ((control & 1u) != 0)
    {
      return -EBUSY;
    }
  if ((candidate.original[0] & PCI_MSI_CONTROL_RESERVED) != 0)
    {
      return -ENOTSUP;
    }

  candidate.identity = NULL;
  *endpoint = candidate;
  endpoint->identity = endpoint;
  endpoint->ready = true;
  return 0;
}

int pcie_msi_endpoint_start(struct pcie_msi_endpoint_s *endpoint,
                            uint32_t address, uint16_t data)
{
  uint32_t current[3];
  uint32_t data_word;
  int cleanup;
  int ret;

  if (!valid(endpoint) || endpoint->owned || endpoint->fault ||
      address == 0 || address > 0xfffffffcu ||
      (address & 3u) != 0)
    {
      return -EINVAL;
    }

  ret = command_ready(endpoint);
  if (ret != 0)
    {
      return ret;
    }
  ret = snapshot(endpoint, current);
  if (ret != 0)
    {
      return ret;
    }
  if (memcmp(current, endpoint->original, sizeof(current)) != 0)
    {
      return -EUCLEAN;
    }

  endpoint->active[0] = configured_control(endpoint->original, false);
  endpoint->active[1] = address;
  data_word = endpoint->original[2];
  endpoint->active[2] = (data_word & 0xffff0000u) | data;

  ret = write_word(endpoint, endpoint->offset, endpoint->active[0]);
  if (ret == 0)
    {
      ret = write_word(endpoint, endpoint->offset + 4u, address);
    }
  if (ret == 0)
    {
      ret = write_halfword(endpoint, endpoint->offset + 8u, data);
    }
  if (ret == 0)
    {
      ret = snapshot(endpoint, current);
      if (ret == 0 && memcmp(current, endpoint->active, sizeof(current)) != 0)
        {
          ret = -EIO;
        }
    }
  if (ret == 0)
    {
      endpoint->active[0] = configured_control(endpoint->original, true);
      ret = write_word(endpoint, endpoint->offset, endpoint->active[0]);
    }
  if (ret == 0)
    {
      ret = read_word(endpoint, endpoint->offset, &current[0]);
      if (ret == 0 && current[0] != endpoint->active[0])
        {
          ret = -EIO;
        }
    }
  if (ret == 0)
    {
      ret = read_word(endpoint, endpoint->offset + 4u, &current[1]);
      if (ret == 0 && current[1] != endpoint->active[1])
        {
          ret = -EIO;
        }
    }
  if (ret == 0)
    {
      ret = read_word(endpoint, endpoint->offset + 8u, &current[2]);
      if (ret == 0 && current[2] != endpoint->active[2])
        {
          ret = -EIO;
        }
    }

  if (ret != 0)
    {
      endpoint->last_error = ret;
      cleanup = restore_disabled(endpoint);
      if (cleanup != 0)
        {
          endpoint->fault = true;
          endpoint->last_error = cleanup;
          return -EUCLEAN;
        }
      return ret;
    }

  endpoint->owned = true;
  endpoint->enabled = true;
  return 0;
}

int pcie_msi_endpoint_stop(struct pcie_msi_endpoint_s *endpoint)
{
  uint32_t disabled;
  uint32_t observed;
  int ret;

  if (!valid(endpoint) || !endpoint->owned || endpoint->fault)
    {
      return -EINVAL;
    }
  if (!endpoint->enabled)
    {
      return 0;
    }

  disabled = endpoint->active[0] & ~PCI_MSI_ENABLE_WORD;
  ret = write_word(endpoint, endpoint->offset, disabled);
  if (ret == 0)
    {
      ret = read_word(endpoint, endpoint->offset, &observed);
      if (ret == 0 && observed != disabled)
        {
          ret = -EIO;
        }
    }
  if (ret != 0)
    {
      endpoint->fault = true;
      endpoint->last_error = ret;
      return ret;
    }

  endpoint->active[0] = disabled;
  endpoint->enabled = false;
  return 0;
}

int pcie_msi_endpoint_close(struct pcie_msi_endpoint_s *endpoint)
{
  int ret;

  if (!valid(endpoint) || !endpoint->owned || endpoint->enabled ||
      endpoint->fault)
    {
      return -EINVAL;
    }

  ret = restore_disabled(endpoint);
  if (ret != 0)
    {
      endpoint->fault = true;
      endpoint->last_error = ret;
      return ret;
    }

  memset(endpoint, 0, sizeof(*endpoint));
  return 0;
}
