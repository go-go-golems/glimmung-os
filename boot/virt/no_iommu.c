/* no_iommu.c — a start without firmware does not know about PCI. So no program gets
 * a device there, and the labs' kernel stays small (nucleus/device/iommu.h). */
#include "../../nucleus/device/iommu.h"

const u64 iommu_bytes = PAGE;
const char *iommu_start(volatile u8 *registers) { return "there is none"; }
const char *iommu_on(void) { return "there is none"; }
int iommu_works(void) { return 0; }
int iommu_let_pass(u16 device) { return 0; }
int iommu_refused(struct refused *r) { return 0; }
int interrupt_allow(u32 n, u16 device, u32 trap, u32 processor) { return 0; }
int interrupt_forbid(u32 n) { return 1; }
u32 interrupt_address(u32 n) { return 0; }
int domain_start(struct domain *d, u16 device, u16 number) { return 0; }
int domain_add(struct domain *d, u64 address, u64 frame) { return 0; }
int domain_end(struct domain *d) { return 1; }
